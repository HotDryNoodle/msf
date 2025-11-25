#ifndef ENDIAN_MACRO_H_
#define ENDIAN_MACRO_H_

#if defined(__GNUC__) || defined(__clang__)          /* GCC / Clang */
#  define BSWAP16(x)  __builtin_bswap16(x)
#  define BSWAP32(x)  __builtin_bswap32(x)
#  define BSWAP64(x)  __builtin_bswap64(x)

#elif defined(_MSC_VER)                              /* MSVC */
#  include <intrin.h>
#  define BSWAP16(x)  _byteswap_ushort(x)
#  define BSWAP32(x)  _byteswap_ulong(x)
#  define BSWAP64(x)  _byteswap_uint64(x)

#elif defined(__INTEL_COMPILER)                      /* ICC */
#  include <immintrin.h>
#  define BSWAP16(x)  _bswap16(x)
#  define BSWAP32(x)  _bswap(x)
#  define BSWAP64(x)  _bswap64(x)

#elif defined(__CC_ARM) || defined(__ARMCC_VERSION)  /* ARMCC / Keil */
#  define BSWAP16(x)  __rev16(x)
#  define BSWAP32(x)  __rev(x)
#  define BSWAP64(x)  __revll(x)

#else                                                /* 纯软件回退 */
static inline unsigned short BSWAP16(unsigned short x)
{
    return ((x & 0xFF00) >> 8) | ((x & 0x00FF) << 8);
}
static inline unsigned BSWAP32(unsigned x)
{
    return ((x & 0xFF000000) >> 24) | ((x & 0x00FF0000) >>  8)
         | ((x & 0x0000FF00) <<  8) | ((x & 0x000000FF) << 24);
}
static inline unsigned long long BSWAP64(unsigned long long x)
{
    return ((x & 0xFF00000000000000ull) >> 56) | ((x & 0x00FF000000000000ull) >> 40)
         | ((x & 0x0000FF0000000000ull) >> 24) | ((x & 0x000000FF00000000ull) >>  8)
         | ((x & 0x00000000FF000000ull) <<  8) | ((x & 0x0000000000FF0000ull) << 24)
         | ((x & 0x000000000000FF00ull) << 40) | ((x & 0x00000000000000FFull) << 56);
}
#endif

#endif /* ENDIAN_MACRO_H_ */