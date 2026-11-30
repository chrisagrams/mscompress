/*
 * indexedmzML index rebuilding.
 *
 * An indexedmzML file ends with a wrapper tail after </mzML>: <indexList> with
 * the byte offset of every <spectrum> and <chromatogram>, <indexListOffset>,
 * <fileChecksum> and </indexedmzML>. Decompression re-encodes binaries and
 * extraction drops spectra, so a tail copied from the source would point at
 * the wrong bytes.
 *
 * mzml_writer_t writes a reconstructed mzML file and builds a fresh index for
 * it. The code doing the writing already knows where each <spectrum> starts
 * (from the stored spectrum positions), and passes those offsets along with
 * the bytes. Chromatograms and </mzML> are only ever in the XML after the last
 * spectrum (the footer), which mzml_writer_write_footer() scans. Nothing is
 * stored in the .msz, so archives written by any version get a correct index.
 */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mscompress.h"

static int is_ws(char c) {
   return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

/* True if p (with avail bytes) starts with "<name" followed by whitespace. */
static int is_open_tag(const char* p, size_t avail, const char* name,
                       size_t n) {
   return avail > n && memcmp(p, name, n) == 0 && is_ws(p[n]);
}

/* First occurrence of needle[0..n) in [p, end), or NULL. */
static const char* find_bytes(const char* p, const char* end,
                              const char* needle, size_t n) {
   while (p < end && (size_t)(end - p) >= n) {
      const char* q = memchr(p, needle[0], (size_t)(end - p) - n + 1);
      if (q == NULL)
         return NULL;
      if (memcmp(q, needle, n) == 0)
         return q;
      p = q + 1;
   }
   return NULL;
}

static int buf_append(mzml_buf_t* b, const char* src, size_t n) {
   if (b->len + n > b->cap) {
      size_t ncap = b->cap ? b->cap : 1 << 12;
      while (ncap < b->len + n)
         ncap *= 2;
      char* tmp = realloc(b->data, ncap);
      if (tmp == NULL)
         return 1;
      b->data = tmp;
      b->cap = ncap;
   }
   memcpy(b->data + b->len, src, n);
   b->len += n;
   return 0;
}

static void buf_free(mzml_buf_t* b) {
   free(b->data);
   memset(b, 0, sizeof(*b));
}

/**
 * @brief Appends an <offset> entry for the element whose opening tag is `tag`.
 *
 * The idRef is the element's id attribute, copied as written (it is already
 * XML-escaped).
 *
 * @param tag Start of the opening tag, "<spectrum ..." or "<chromatogram ...".
 * @param avail Bytes readable from tag.
 * @return 0 on success, 1 if no id attribute was found or on allocation failure.
 */
static int add_entry(mzml_buf_t* out, const char* tag, size_t avail,
                     uint64_t offset) {
   const char* end = memchr(tag, '>', avail);
   const char* id = NULL;
   if (end == NULL)
      return 1;
   for (const char* p = tag; (p = find_bytes(p, end, "id=", 3)) != NULL;
        p += 3) {
      if (is_ws(p[-1])) {
         id = p + 3;
         break;
      }
   }
   if (id == NULL || id >= end || (*id != '"' && *id != '\''))
      return 1;

   char quote = *id++;
   const char* id_end = memchr(id, quote, (size_t)(end - id));
   if (id_end == NULL)
      return 1;

   if (buf_append(out, "      <offset idRef=\"", 21))
      return 1;
   /* A single-quoted id may contain '"', which a double-quoted idRef cannot. */
   for (const char* s = id; s < id_end;) {
      const char* dq = memchr(s, '"', (size_t)(id_end - s));
      const char* stop = dq ? dq : id_end;
      if (buf_append(out, s, (size_t)(stop - s)))
         return 1;
      if (dq == NULL)
         break;
      if (buf_append(out, "&quot;", 6))
         return 1;
      s = dq + 1;
   }
   char num[48];
   int n = snprintf(num, sizeof(num), "\">%" PRIu64 "</offset>\n", offset);
   return buf_append(out, num, (size_t)n);
}

void mzml_writer_init(mzml_writer_t* w, int fd) {
   memset(w, 0, sizeof(*w));
   w->fd = fd;
}

void mzml_writer_free(mzml_writer_t* w) {
   buf_free(&w->spec);
   buf_free(&w->chrom);
}

/**
 * @brief Writes part of a reconstructed mzML file before its footer.
 * @param spec Offsets within buf of the <spectrum> tags it contains.
 */
void mzml_writer_write(mzml_writer_t* w, const char* buf, size_t len,
                       const size_t* spec, size_t n_spec) {
   for (size_t i = 0; i < n_spec && !w->failed; i++) {
      if (add_entry(&w->spec, buf + spec[i], len - spec[i], w->written + spec[i]))
         w->failed = 1;
      else
         w->n_spec++;
   }
   write_to_file(w->fd, (char*)buf, len);
   w->written += len;
}

/**
 * @brief Writes the indexedmzML wrapper tail that follows </mzML>.
 *
 * Uses the layout ProteoWizard writes, so an unchanged file round-trips
 * byte-for-byte. <fileChecksum> is copied from the source tail, so it is stale
 * whenever the output differs from the source (recomputing it is #302).
 */
static void write_index(mzml_writer_t* w, const char* tail, size_t tail_len) {
   mzml_buf_t out = {0};
   char tmp[128];
   int n;
   int ok = 1;

   n = snprintf(tmp, sizeof(tmp), "\n  <indexList count=\"%d\">\n",
                (w->n_spec > 0) + (w->n_chrom > 0));
   ok = ok && !buf_append(&out, tmp, (size_t)n);
   if (w->n_spec > 0) {
      ok = ok && !buf_append(&out, "    <index name=\"spectrum\">\n", 28);
      ok = ok && !buf_append(&out, w->spec.data, w->spec.len);
      ok = ok && !buf_append(&out, "    </index>\n", 13);
   }
   if (w->n_chrom > 0) {
      ok = ok && !buf_append(&out, "    <index name=\"chromatogram\">\n", 32);
      ok = ok && !buf_append(&out, w->chrom.data, w->chrom.len);
      ok = ok && !buf_append(&out, "    </index>\n", 13);
   }
   /* "\n  " precedes <indexList>, which is what indexListOffset points at. */
   n = snprintf(tmp, sizeof(tmp),
                "  </indexList>\n  <indexListOffset>%" PRIu64
                "</indexListOffset>\n",
                w->written + 3);
   ok = ok && !buf_append(&out, tmp, (size_t)n);

   const char* end = tail + tail_len;
   const char* cs = find_bytes(tail, end, "<fileChecksum>", 14);
   const char* ce = cs ? find_bytes(cs, end, "</fileChecksum>", 15) : NULL;
   if (ce != NULL) {
      ok = ok && !buf_append(&out, "  ", 2);
      ok = ok && !buf_append(&out, cs, (size_t)(ce + 15 - cs));
      ok = ok && !buf_append(&out, "\n", 1);
   }
   ok = ok && !buf_append(&out, "</indexedmzML>\n", 15);

   if (ok)
      write_to_file(w->fd, out.data, out.len);
   else {
      MSZ_WARN("mzml_writer: out of memory; writing the stored index "
               "unchanged.\n");
      write_to_file(w->fd, (char*)tail, tail_len);
   }
   buf_free(&out);
}

/**
 * @brief Writes the rest of the file: the XML after the last spectrum.
 *
 * Indexes the chromatograms in it and writes it up to </mzML>. When an
 * indexedmzML index follows, it is replaced by one of the output just
 * written; anything else is written as it was. Frees the writer's buffers.
 */
void mzml_writer_write_footer(mzml_writer_t* w, const char* buf, size_t len) {
   const char* end = buf + len;
   const char* close = find_bytes(buf, end, "</mzML>", 7);
   const char* body_end = close ? close + 7 : end;

   for (const char* c = buf;
        !w->failed && (c = find_bytes(c, body_end, "<chromatogram", 13)) != NULL;
        c += 13) {
      if (!is_open_tag(c, (size_t)(end - c), "<chromatogram", 13))
         continue;
      if (add_entry(&w->chrom, c, (size_t)(end - c), w->written + (size_t)(c - buf)))
         w->failed = 1;
      else
         w->n_chrom++;
   }

   size_t body = (size_t)(body_end - buf);
   write_to_file(w->fd, (char*)buf, body);
   w->written += body;

   const char* tail = body_end;
   const char* p = tail;
   while (p < end && is_ws(*p))
      p++;
   int indexed = (size_t)(end - p) >= 10 && memcmp(p, "<indexList", 10) == 0;
   if (indexed && w->failed)
      MSZ_WARN("mzml_writer: could not rebuild the index; writing the stored "
               "one unchanged.\n");
   if (indexed && !w->failed)
      write_index(w, tail, (size_t)(end - tail));
   else if (end > tail)
      write_to_file(w->fd, (char*)tail, (size_t)(end - tail));

   mzml_writer_free(w);
}
