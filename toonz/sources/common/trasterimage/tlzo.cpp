// LZO1X stream decoder. Toonz Raster levels store their frames in this
// format, which is described at https://docs.kernel.org/staging/lzo.html
//
// A stream is a sequence of instructions. Each one copies a run of literal
// bytes from the input or a block of earlier output. The meaning of opcodes
// 0..15 depends on how many literals the previous instruction copied.

#include "tlzo.h"

#include <algorithm>
#include <cstring>

namespace {

class Decoder {
  const unsigned char *m_ip, *m_ipEnd;
  unsigned char *m_op, *m_opBegin, *m_opEnd;

public:
  Decoder(const unsigned char *src, size_t srcSize, unsigned char *dst,
          size_t dstSize)
      : m_ip(src)
      , m_ipEnd(src + srcSize)
      , m_op(dst)
      , m_opBegin(dst)
      , m_opEnd(dst + dstSize) {}

  bool run(size_t dstSize);

private:
  bool byte(unsigned &v) {
    if (m_ip >= m_ipEnd) return false;
    v = *m_ip++;
    return true;
  }

  // Extends a zero length field: each zero byte adds 255, then the first
  // non-zero byte is added along with base.
  bool extend(unsigned base, size_t &length) {
    size_t zeros = 0;
    while (m_ip < m_ipEnd && *m_ip == 0) {
      ++zeros, ++m_ip;
      if (zeros > ((size_t)-1) / 512) return false;
    }
    unsigned v;
    if (!byte(v)) return false;
    length = zeros * 255 + base + v;
    return true;
  }

  bool literals(size_t n) {
    if ((size_t)(m_ipEnd - m_ip) < n || (size_t)(m_opEnd - m_op) < n)
      return false;
    memcpy(m_op, m_ip, n);
    m_op += n, m_ip += n;
    return true;
  }

  bool match(size_t distance, size_t length) {
    if (distance == 0 || distance > (size_t)(m_op - m_opBegin) ||
        (size_t)(m_opEnd - m_op) < length)
      return false;
    const unsigned char *from = m_op - distance;
    if (distance >= length)
      memcpy(m_op, from, length);
    else if (length <= 16)
      for (size_t i = 0; i < length; ++i) m_op[i] = from[i];
    else {
      // Overlapping: the output repeats with period 'distance', so each
      // copy from 'from' can be as long as everything written so far.
      for (size_t done = 0; done < length;) {
        size_t chunk = std::min(length - done, distance + done);
        memcpy(m_op + done, from, chunk);
        done += chunk;
      }
    }
    m_op += length;
    return true;
  }
};

bool Decoder::run(size_t dstSize) {
  // state: literals copied by the previous instruction; 4 means 4 or more.
  unsigned state = 0, op;

  if (m_ip < m_ipEnd && m_ip[0] > 17) {
    size_t n = *m_ip++ - 17u;
    if (!literals(n)) return false;
    state = n < 4 ? (unsigned)n : 4;
  }

  for (;;) {
    if (!byte(op)) return false;

    size_t length, distance;
    unsigned trailing;  // literals that follow a match

    if (op >= 64) {
      // 01LDDDSS / 1LLDDDSS: 3..8 bytes within 2 KiB
      unsigned h;
      if (!byte(h)) return false;
      length   = (op >> 5) + 1;
      distance = ((size_t)h << 3) + ((op >> 2) & 7) + 1;
      trailing = op & 3;
    } else if (op >= 32) {
      // 001LLLLL + LE16: block within 16 KiB
      length = op & 31;
      if (length == 0 && !extend(31, length)) return false;
      length += 2;
      unsigned lo, hi;
      if (!byte(lo) || !byte(hi)) return false;
      distance = ((size_t)hi << 6) + (lo >> 2) + 1;
      trailing = lo & 3;
    } else if (op >= 16) {
      // 0001HLLL + LE16: block within 16..48 KiB, or the end marker
      length = op & 7;
      if (length == 0 && !extend(7, length)) return false;
      length += 2;
      unsigned lo, hi;
      if (!byte(lo) || !byte(hi)) return false;
      distance = ((size_t)(op & 8) << 11) + ((size_t)hi << 6) + (lo >> 2);
      if (distance == 0)
        return m_ip == m_ipEnd && (size_t)(m_op - m_opBegin) == dstSize;
      distance += 16384;
      trailing = lo & 3;
    } else if (state == 0) {
      // 0000LLLL: a run of 4 or more literals
      length = op;
      if (length == 0 && !extend(15, length)) return false;
      if (!literals(length + 3)) return false;
      state = 4;
      continue;
    } else {
      // 0000DDSS + H: 2 bytes within 1 KiB after 1..3 literals, or
      // 3 bytes at 2..3 KiB after a longer literal run
      unsigned h;
      if (!byte(h)) return false;
      distance = ((size_t)h << 2) + ((op >> 2) & 3) + 1;
      length   = 2;
      if (state == 4) distance += 2048, length = 3;
      trailing = op & 3;
    }

    if (!match(distance, length) || !literals(trailing)) return false;
    state = trailing;
  }
}

}  // namespace

namespace TLzo {

bool decompress(const unsigned char *src, size_t srcSize, unsigned char *dst,
                size_t dstSize) {
  if (!src || !dst) return false;
  return Decoder(src, srcSize, dst, dstSize).run(dstSize);
}

}  // namespace TLzo
