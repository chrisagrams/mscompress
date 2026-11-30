/*
 * indexedmzML index rebuilding.
 *
 * An indexedmzML file ends with a wrapper tail after </mzML>: <indexList> with
 * the byte offset of every <spectrum> and <chromatogram>, <indexListOffset>,
 * <fileChecksum> and </indexedmzML>. Decompression re-encodes binaries and
 * extraction drops spectra, so a tail copied from the source would point at
 * the wrong bytes.
 *
 * mzml_writer_t sits between the code that reconstructs an mzML file and the
 * output fd. It records the output offset of every <spectrum>/<chromatogram>
 * opening tag as the bytes go by and holds back whatever follows </mzML>. When
 * that held-back tail is an indexedmzML index, mzml_writer_finish() writes a
 * fresh one instead; anything else (plain mzML) is written unchanged. Nothing
 * is stored in the .msz, so archives written by any version get a correct
 * index.
 *
 * Opening tags are found lexically: outside comments and CDATA, '<' only
 * starts markup, and base64 binaries never contain it.
 */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mscompress.h"

#define MZML_END "</mzML>"
#define MZML_END_LEN 7
/* Longest partial tag carried between writes (opening tags are far shorter). */
#define MZML_MAX_TAG (1 << 20)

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
 * @param tag The complete opening tag, "<spectrum ...>" or "<chromatogram ...>".
 * @param len Length of tag, through its '>'.
 * @return 0 on success, 1 if no id attribute was found or on allocation failure.
 */
static int add_entry(mzml_buf_t* out, const char* tag, size_t len,
                     uint64_t offset) {
   const char* end = tag + len;
   const char* id = NULL;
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

/**
 * @brief Handles one complete tag ("<" through ">") at output offset `offset`.
 * @return 1 if the tag is </mzML>, otherwise 0.
 */
static int on_tag(mzml_writer_t* w, const char* tag, size_t len,
                  uint64_t offset) {
   if (is_open_tag(tag, len, "<spectrum", 9)) {
      if (add_entry(&w->spec, tag, len, offset) == 0)
         w->n_spec++;
      else
         w->missed++;
   } else if (is_open_tag(tag, len, "<chromatogram", 13)) {
      if (add_entry(&w->chrom, tag, len, offset) == 0)
         w->n_chrom++;
      else
         w->missed++;
   } else if (len == MZML_END_LEN && memcmp(tag, MZML_END, MZML_END_LEN) == 0) {
      return 1;
   }
   return 0;
}

/* Gives up on the rebuild: writes what was held back and passes the rest
 * through, so the output is what it would have been without the writer. */
static void give_up(mzml_writer_t* w) {
   MSZ_WARN("mzml_writer: out of memory; writing the stored index unchanged.\n");
   w->failed = 1;
   if (w->tail.len > 0)
      write_to_file(w->fd, w->tail.data, w->tail.len);
   w->tail.len = 0;
}

/**
 * @brief Scans buf (written at output offset w->written) for tags.
 * @return Bytes of buf up to and including </mzML>, or len if it is not in buf.
 */
static size_t scan(mzml_writer_t* w, const char* buf, size_t len) {
   const char* p = buf;
   const char* end = buf + len;

   /* Finish a tag left open by the previous write. */
   if (w->carry.len > 0) {
      const char* gt = memchr(p, '>', len);
      size_t n = gt ? (size_t)(gt - p) + 1 : len;
      if (buf_append(&w->carry, p, n)) {
         give_up(w);
         return len;
      }
      if (gt == NULL) {
         if (w->carry.len > MZML_MAX_TAG)  // not a tag we can use: drop it
            w->carry.len = 0;
         return len;
      }
      w->past_end = on_tag(w, w->carry.data, w->carry.len, w->carry_off);
      w->carry.len = 0;
      p = gt + 1;
      if (w->past_end)
         return (size_t)(p - buf);
   }

   while (p < end && (p = memchr(p, '<', (size_t)(end - p))) != NULL) {
      const char* gt = memchr(p, '>', (size_t)(end - p));
      if (gt == NULL) {
         w->carry_off = w->written + (uint64_t)(p - buf);
         if (buf_append(&w->carry, p, (size_t)(end - p)))
            give_up(w);
         return len;
      }
      w->past_end =
          on_tag(w, p, (size_t)(gt - p) + 1, w->written + (uint64_t)(p - buf));
      if (w->past_end)
         return (size_t)(gt + 1 - buf);
      p = gt + 1;
   }
   return len;
}

void mzml_writer_init(mzml_writer_t* w, int fd) {
   memset(w, 0, sizeof(*w));
   w->fd = fd;
}

/**
 * @brief Writes len bytes of a reconstructed mzML file to the writer's fd.
 *
 * Bytes after </mzML> are held back until mzml_writer_finish().
 */
void mzml_writer_write(mzml_writer_t* w, const char* buf, size_t len) {
   if (len == 0)
      return;
   if (w->failed) {
      write_to_file(w->fd, (char*)buf, len);
      return;
   }
   if (w->past_end) {
      if (buf_append(&w->tail, buf, len)) {
         give_up(w);
         write_to_file(w->fd, (char*)buf, len);
      }
      return;
   }

   size_t body = scan(w, buf, len);
   write_to_file(w->fd, (char*)buf, body);
   w->written += body;
   if (body < len) {
      if (w->failed)
         write_to_file(w->fd, (char*)buf + body, len - body);
      else if (buf_append(&w->tail, buf + body, len - body)) {
         give_up(w);
         write_to_file(w->fd, (char*)buf + body, len - body);
      }
   }
}

/**
 * @brief Writes the indexedmzML wrapper tail that follows </mzML>.
 *
 * Uses the layout ProteoWizard writes, so an unchanged file round-trips
 * byte-for-byte. <fileChecksum> is copied from the source tail, so it is stale
 * whenever the output differs from the source (recomputing it is #302).
 */
static void write_index(mzml_writer_t* w) {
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

   const char* end = w->tail.data + w->tail.len;
   const char* cs = find_bytes(w->tail.data, end, "<fileChecksum>", 14);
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
      write_to_file(w->fd, w->tail.data, w->tail.len);
   }
   buf_free(&out);
}

/**
 * @brief Writes what follows </mzML> and frees the writer's buffers.
 *
 * An indexedmzML index there is replaced by one of the output just written;
 * anything else is written as it was.
 */
void mzml_writer_finish(mzml_writer_t* w) {
   const char* p = w->tail.data;
   const char* end = p + w->tail.len;
   while (p < end && is_ws(*p))
      p++;

   if (!w->failed && (size_t)(end - p) >= 10 &&
       memcmp(p, "<indexList", 10) == 0) {
      if (w->missed > 0)
         MSZ_WARN("mzml_writer: %" PRIu64 " element(s) have no id and are "
                  "missing from the rebuilt index.\n", w->missed);
      write_index(w);
   } else if (w->tail.len > 0) {
      write_to_file(w->fd, w->tail.data, w->tail.len);
   }

   buf_free(&w->spec);
   buf_free(&w->chrom);
   buf_free(&w->carry);
   buf_free(&w->tail);
}
