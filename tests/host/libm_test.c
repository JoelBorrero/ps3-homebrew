/* Host test for ticket 040's sin, sinf, cosf and rand (translator/runtime/libc.c, rt_math.h; docs/translator.md, "Sine
 * and cosine (040)"). The references are bit patterns worked out in decimal with 150 digits by the script below, never
 * by a maths library: x, and the double nearest its sine or cosine; for sin also what is left, rounded, so an error in
 * units of the last place can be told to far less than one. The inputs: both zeros, the smallest numbers, each side of
 * 2^-27, multiples of pi/2 with both neighbours, the doubles and floats closest to a multiple of pi/2 in every binade up to
 * the end of the range, 2^27 * pi/2, the end itself, and seeded random ones. The test works out each error itself and prints
 * the worst, whether it is in the bound, and the FNV-1a 64 of all the raw results, which is the same on every CPU:
 * tests/big-endian/libm_test.c runs the same file. A number out of the range must stop (exit 3), seen from a child. The
 * values of rand come from newlib's recurrence, worked out in Python. Prints what it checks; exits 0 only when every
 * check passes. */
#define _POSIX_C_SOURCE 200809L
#include "../../translator/runtime/runtime.c"

#include <sys/wait.h>

#if 0 /* Makes the two tables: sed -n '/^#if 0/,/^#endif/p' tests/host/libm_test.c | sed '1d;$d' | python3 - */
from decimal import Decimal as D, getcontext
from math import inf, nextafter
import random, struct
getcontext().prec = 150
def arctan(n):  # of 1 / n
    s = t = D(1) / n; k = 1
    while abs(t) > D(10) ** -148: t = -t / (n * n); k += 2; s += t / k
    return s
half = 2 * (4 * arctan(5) - arctan(239))  # pi / 2
def trig(x, quadrant):  # sin(x + quadrant * pi / 2), from the series
    n = int((x / half).to_integral_value()); r = x - n * half; q = (n + quadrant) % 4
    k = 1 - q % 2; t = r if k else D(1); s = D(0)
    while abs(t) > D(10) ** -400: s += t; t = -t * r * r / ((k + 1) * (k + 2)); k += 2
    return -s if q & 2 else s
def bits(v, single=False):
    return struct.unpack('>I', struct.pack('>f', v))[0] if single else struct.unpack('>Q', struct.pack('>d', v))[0]
def single(v): return struct.unpack('>f', struct.pack('>f', v))[0]
def closest(e, size):  # m * 2^e next to a multiple of pi / 2, m below 2^size: the last convergents of (pi / 2) / 2^e
    a = half / D(2) ** e; p, q, p1, q1, out = 1, 0, 0, 1, []
    while True:
        i = int(a); p, p1 = i * p + p1, p; q, q1 = i * q + q1, q
        if p >= 2 ** size or q > 2 ** 27: return [float(m) * 2.0 ** e for m in out[-2:]]
        out.append(p); a = 1 / (a - i)
def inputs(size, up):
    top = float(half * 2 ** 27) if size == 53 else single(float(half * 2 ** 27))
    while D(top) > half * 2 ** 27: top = up(top, -1)
    v = [0.0, -0.0, top, -top, up(top, -1), 2.0 ** -27, up(2.0 ** -27, -1), -2.0 ** -27, 2.0 ** -28, 1e-9, 0.5, 1.0, -1.0, 3.0]
    v += [2.0 ** -1074, -2.0 ** -1022, 2.0 ** -500] if size == 53 else [2.0 ** -149, -2.0 ** -126, 2.0 ** -60]
    for k in [0.5, 1, -1, 1.5, 2, 3, 4, 5, 8, -100, 12345, 2 ** 20 + 1, 2 ** 26 + 1, 2 ** 27 - 1]:
        near = single(float(half * D(k))) if size == 24 else float(half * D(k))
        v += [near, up(near, 1), up(near, -1)]
    for e in range(28): v += closest(e + 1 - size, size)
    # near the worst of 24 million random ones for sine and cosine
    v += [float.fromhex("0x1.2eb016e7d87a9p+1"), float.fromhex("0x1.2b3a75aa49442p+1")]
    r = random.Random(40)
    v += [r.uniform(-4, 4) for _ in range(20)] + [r.uniform(-1, 1) * 2.0 ** r.uniform(0, 27) for _ in range(30)]
    v = [single(x) if size == 24 else x for x in v]
    return sorted({bits(x, size == 24): x for x in v if abs(D(x)) <= half * 2 ** 27}.items())
def next_single(v, way):
    b = bits(v, True) + (way if v > 0 else -way); return struct.unpack('>f', struct.pack('>I', b))[0]
print('/* x, then its sine: the nearest double and the rest */\nstatic const uint64_t sines[][3] = {')
for b, x in inputs(53, lambda v, way: nextafter(v, way * inf)):
    s = trig(D(x), 0) if x else D(0); hi = float(s)
    print('  {0x%016x, 0x%016x, 0x%016x},' % (b, bits(-0.0 if b >> 63 and not x else hi), bits(float(s - D(hi)))))
print('};\n/* x (single), its sine and its cosine, both as the nearest double */\nstatic const uint64_t singles[][3] = {')
for b, x in inputs(24, next_single):
    s = float(trig(D(x), 0)) if x else x
    print('  {0x%08x, 0x%016x, 0x%016x},' % (b, bits(s), bits(float(trig(D(x), 1)))))
print('};')
#endif

/* x, then its sine: the nearest double and the rest */
static const uint64_t sines[][3] = {
  {0x0000000000000000, 0x0000000000000000, 0x0000000000000000},
  {0x0000000000000001, 0x0000000000000001, 0x0000000000000000},
  {0x20b0000000000000, 0x20b0000000000000, 0x816f790cdc11946d},
  {0x3e112e0be826d695, 0x3e112e0be826d695, 0xba2a68cd9e985016},
  {0x3e30000000000000, 0x3e30000000000000, 0xba85555555555555},
  {0x3e3fffffffffffff, 0x3e3fffffffffffff, 0xbab5555555555553},
  {0x3e40000000000000, 0x3e40000000000000, 0xbab5555555555555},
  {0x3fe0000000000000, 0x3fdeaee8744b05f0, 0xbc5789b43c9b027d},
  {0x3fe921fb54442d17, 0x3fe6a09e667f3bcc, 0xbc8599413fb2a35b},
  {0x3fe921fb54442d18, 0x3fe6a09e667f3bcc, 0x3c87a7fb8d4bd43f},
  {0x3fe921fb54442d19, 0x3fe6a09e667f3bcd, 0x3c63a4e169292f60},
  {0x3fead08faa05d6b8, 0x3fe7c8f1ce7f61ce, 0x3c8a2e92b285fbb4},
  {0x3fee9cc916a0bad8, 0x3fea26fce4b9a137, 0x3c7a52c210e1f4c6},
  {0x3ff0000000000000, 0x3feaed548f090cee, 0x3c406374f484e288},
  {0x3ff21501c33b52c8, 0x3fecf164ea00ee82, 0x3c80d2a744cd6a7c},
  {0x3ff50865734d24c0, 0x3feef484121c3d47, 0x3c8a2912f59c7502},
  {0x3ff921fb54442d17, 0x3ff0000000000000, 0xb96a0a9001e2d3d8},
  {0x3ff921fb54442d18, 0x3ff0000000000000, 0xb92377ce858a5d48},
  {0x3ff921fb54442d19, 0x3ff0000000000000, 0xb950c8d39d9cefa2},
  {0x3ff921fb54442d20, 0x3ff0000000000000, 0xb9bdd4f720e039ae},
  {0x4002b3a75aa49442, 0x3fe70aa18c81d13f, 0x3c76d88ab4fe8c76},
  {0x4002d97c7f3321d1, 0x3fe6a09e667f3bd0, 0xbc467cfc2b32fc0b},
  {0x4002d97c7f3321d2, 0x3fe6a09e667f3bcd, 0x3c73267a12a5e3d6},
  {0x4002d97c7f3321d3, 0x3fe6a09e667f3bca, 0x3c848e49d5591380},
  {0x4002eb016e7d87a9, 0x3fe66edafcb8379b, 0x3c7bac46bd7f4f14},
  {0x4008000000000000, 0x3fc210386db6d55b, 0x3c63c7205d08d063},
  {0x40082efcdc311890, 0x3fbe4d93c5bc544f, 0xbbf1693ba075a9f2},
  {0x40084dd015f226dc, 0x3fba79446f17492e, 0x3c581fed75a447d9},
  {0x400921fb54442d17, 0x3cc469898cc51702, 0xb961f1976b7ed901},
  {0x400921fb54442d18, 0x3ca1a62633145c07, 0xb92f1976b7ed8fbd},
  {0x400921fb54442d19, 0xbcb72cece675d1fd, 0x395c1cd129024e0b},
  {0x40095b0a5de4a260, 0xbf9c8692f0965162, 0xbc254dfa514baca1},
  {0x400d8dfc8d18c6c4, 0xbfe0ccf3571e1db2, 0x3c8a7acd52b9fab3},
  {0x400d912a386ce7b6, 0xbfe0d7c40a080a7f, 0xbc8c1a1d09b80587},
  {0x4012d97c7f3321d1, 0xbff0000000000000, 0x39a74d8495d97fca},
  {0x4012d97c7f3321d2, 0xbff0000000000000, 0x3955e6c8563ba8f1},
  {0x4012d97c7f3321d3, 0xbff0000000000000, 0x399421cfdf14758a},
  {0x4013092a97e098ed, 0xbfeff71f05af0280, 0xbc8f2d9d2a1c6613},
  {0x401921fb54442d17, 0xbcd469898cc51702, 0x3971f1976b7ed912},
  {0x401921fb54442d18, 0xbcb1a62633145c07, 0x393f1976b7ed8fbf},
  {0x401921fb54442d19, 0x3cc72cece675d1fd, 0xb96c1cd129024e11},
  {0x401f6a7a2955385d, 0x3ff0000000000000, 0xb9acee8b0af73ca0},
  {0x401f6a7a2955385e, 0x3ff0000000000000, 0xb96e6b32b0a831c0},
  {0x401f6a7a2955385f, 0x3ff0000000000000, 0xb98b7b6d2c77265f},
  {0x40215ed565029cba, 0x3fe59114b46bdc8f, 0x3c34097dbfec91a2},
  {0x402921fb54442d17, 0xbce469898cc51702, 0x3981f1976b7ed954},
  {0x402921fb54442d18, 0xbcc1a62633145c07, 0x394f1976b7ed8fca},
  {0x402921fb54442d19, 0x3cd72cece675d1fd, 0xb97c1cd129024e29},
  {0x402bfdea183d2acd, 0x3fefae6ce3ce4ed3, 0xbc8ed37bdb7517dd},
  {0x4036647fd8fb1865, 0xbfd901c2e9686d70, 0x3c485fb622fa081d},
  {0x4046c6cbc45dc8de, 0x3ff0000000000000, 0xb8504bfe27f01e31},
  {0x404d0f4a996ed424, 0x3ff0000000000000, 0xb9836b383e926659},
  {0x4056c6cbc45dc8de, 0xbc36d61b58c99c43, 0x38ad8d2a16b7bd6e},
  {0x4062a738888a9978, 0xbff0000000000000, 0x39835217e9a1166e},
  {0x4066c6cbc45dc8de, 0x3c46d61b58c99c43, 0xb8bd8d2a16b7bd6e},
  {0x4076c6cbc45dc8de, 0x3c56d61b58c99c43, 0xb8cd8d2a16b7bd6e},
  {0x4086c6cbc45dc8de, 0x3c66d61b58c99c43, 0xb8dd8d2a16b7bd6e},
  {0x408b7099e6806f3c, 0xbff0000000000000, 0x39828b5ff1d434dd},
  {0x4096c6cbc45dc8de, 0x3c76d61b58c99c43, 0xb8ed8d2a16b7bd6e},
  {0x40a23f8c5bcf003e, 0xbff0000000000000, 0x39810a2900d865d2},
  {0x40a6c6cbc45dc8de, 0x3c86d61b58c99c43, 0xb8fd8d2a16b7bd6e},
  {0x40a80c9ada5bc9a1, 0xbfdc51761241b7e5, 0x3c7bd52c0420569a},
  {0x40ace77e3316f7b8, 0xbfebc08df6d151f8, 0x3c83261317788eef},
  {0x40b4832c1016648e, 0xbff0000000000000, 0x397c713e32b1302d},
  {0x40b6c6cbc45dc8de, 0x3c96d61b58c99c43, 0xb90d8d2a16b7bd6f},
  {0x40c5a4fbea3a16b6, 0xbff0000000000000, 0x3972b23668707c13},
  {0x40c6c6cbc45dc8de, 0x3ca6d61b58c99c43, 0xb91d8d2a16b7bd72},
  {0x40c86a74b2b38302, 0xbfdf7f0ee7168baf, 0x3c770d615271a07a},
  {0x40d2efdec30a2e89, 0x3ff0000000000000, 0xbb2e011b018302db},
  {0x40d2efdec30a2e8a, 0x3ff0000000000000, 0xbaf177858ac50a39},
  {0x40d2efdec30a2e8b, 0x3ff0000000000000, 0xbb09731984b8fece},
  {0x40d635e3d74befca, 0xbff0000000000000, 0x395542988ba47cc9},
  {0x40e5ed6fe0c30340, 0x3ff0000000000000, 0xb99dfe4e71d98dbd},
  {0x40e635e3d74befca, 0x3cba15417e407485, 0x391d9ce695b75092},
  {0x40e67e57cdd4dc54, 0xbff0000000000000, 0x3947fc169e1495c8},
  {0x40f67e57cdd4dc54, 0xbcb396f53352c401, 0x39427a31de12c8d2},
  {0x4102a62f5931e4ee, 0xbfef9589621278fa, 0x3c83d48851a8ede3},
  {0x41139c6fd67805a7, 0xbff0000000000000, 0x39146040ce74732e},
  {0x4117aa48ec06bd69, 0x3fed2fe904d241b0, 0xbc8bf810449ef485},
  {0x41193c05c9ed3cbc, 0x3ff0000000000000, 0xb960ce36a6a861f7},
  {0x411b5c9db2aa9bfa, 0x3fda3cc96efddefb, 0xbc551acab4612f7c},
  {0x41239c6fd67805a7, 0x3c9988efe18ff83f, 0x393662d9427328d7},
  {0x412a9adcc7f96cf0, 0xbff0000000000000, 0x397a94e768e26e36},
  {0x41339c6fd67805a7, 0xbca988efe18ff83f, 0xb94662d9427328d6},
  {0x413921fce663e25c, 0x3ff0000000000000, 0xbbc270afcff61450},
  {0x413921fce663e25d, 0x3ff0000000000000, 0xbbbb77426a112bc0},
  {0x413921fce663e25e, 0x3ff0000000000000, 0xbbf120d2534362ee},
  {0x4139eb7148f354d6, 0x3ff0000000000000, 0xb91a5be9400b55e5},
  {0x4149eb7148f354d6, 0xbc9d0afa32c646ca, 0xb918a3e8edd44242},
  {0x415453a564b60ab1, 0x3fd0d248ad666e91, 0xbc47f1ebdef3cee9},
  {0x4159eb7148f354d6, 0x3cad0afa32c646ca, 0x3928a3e8edd4423f},
  {0x416b951f1572eba5, 0xbff0000000000000, 0x387ead7c8117d252},
  {0x41712b5a2e9fe954, 0x3fee6fcd0500d938, 0x3c8634da4f4f28be},
  {0x4171f2c209f86ed8, 0x3ce23e5c1795c7f9, 0x397931b63ff56bbb},
  {0x4174456bdcf64b08, 0xbff0000000000000, 0x3959eaa4ff482bd1},
  {0x417b951f1572eba5, 0x3c4f54f5227a4e84, 0xb8a01b19345a7a1c},
  {0x41857cf45c5f23e5, 0xbfe80f2b1a96b2fa, 0x3c8c667bbe78c2d5},
  {0x418b951f1572eba5, 0xbc5f54f5227a4e84, 0x38b01b19345a7a1c},
  {0x419921fb5a8cabec, 0x3feffffffffffffe, 0x3c795bbbf1d0ee1d},
  {0x419921fb5a8cabed, 0x3ff0000000000000, 0xbc6e00ca606ef72d},
  {0x419921fb5a8cabee, 0x3ff0000000000000, 0xbc8bae43291ff2a4},
  {0x419b951f1572eba5, 0xbc6f54f5227a4e84, 0x38c01b19345a7a1c},
  {0x41a921fb511fedad, 0xbfeffffffffffffe, 0x3c7a404c6b55ff2f},
  {0x41a921fb511fedae, 0xbff0000000000000, 0x3c80fa3aaeae4595},
  {0x41a921fb511fedaf, 0xbfeffffffffffffa, 0x3c84d44f27b18b84},
  {0x41a921fb54442d17, 0xbe6469898cc51700, 0xbb05767ab746042c},
  {0x41a921fb54442d18, 0xbe41a62633145c07, 0x3ad6b537a90b53ce},
  {0x8000000000000000, 0x8000000000000000, 0x0000000000000000},
  {0x8010000000000000, 0x8010000000000000, 0x8000000000000000},
  {0xbe40000000000000, 0xbe40000000000000, 0x3ab5555555555555},
  {0xbfd42393499b4210, 0xbfd3cee9bf6c0c9f, 0x3c4dcc42657f881a},
  {0xbfd531805ae9aca0, 0xbfd4cee2ae5603b6, 0x3c568f7780d4365b},
  {0xbfde546a0b979000, 0xbfdd3508b4489afc, 0x3c5781255af0ea87},
  {0xbfdfb9488e943ec0, 0xbfde70c681cb982d, 0x3c7b92d9c8e2b20d},
  {0xbfec828b843e15b7, 0xbfe8e297e946add0, 0x3c6f92d15d2b365a},
  {0xbff0000000000000, 0xbfeaed548f090cee, 0xbc406374f484e288},
  {0xbff367fb4b90ebec, 0xbfedf8e181019d65, 0xbc7837903976d85d},
  {0xbff921fb54442d17, 0xbff0000000000000, 0x396a0a9001e2d3d8},
  {0xbff921fb54442d18, 0xbff0000000000000, 0x392377ce858a5d48},
  {0xbff921fb54442d19, 0xbff0000000000000, 0x3950c8d39d9cefa2},
  {0xbffb94c667585376, 0xbfefa0458426a2c3, 0xbc8024114aa4b878},
  {0xbffbd975c55df874, 0xbfef8a31ee81ca6c, 0x3c84a5cb3fd517da},
  {0xc004b35d49a9160e, 0xbfe0d5d7592b1718, 0x3c8dacb403fe7fcd},
  {0xc007b024a786890a, 0xbfc6fd4eb192791d, 0xbc6d2b0c8554817a},
  {0xc007c8bf41e767d0, 0xbfc579a17a228627, 0xbc48679b725cd42c},
  {0xc008bab73dff0d94, 0xbfa9ce38b8fce466, 0xbc3100809ffde64d},
  {0xc00df63a2e09a552, 0x3fe22a19c779099f, 0xbc55029dfa83105d},
  {0xc00e2ae493c7b00a, 0x3fe2d5fa4f4b1aa1, 0xbc829e9619c6a43f},
  {0xc0236c957ee7c158, 0x3fd222a2dc73af52, 0xbc782440c0fe65c5},
  {0xc063a28c59d5433a, 0x3d1ee4e6ebf3f3f3, 0xb9b4097c97f67fd3},
  {0xc063a28c59d5433b, 0xbcd1b19140c0c0d5, 0xb922f92fec6610da},
  {0xc063a28c59d5433c, 0xbd208d8c8a060607, 0x39c5fb41b40515ba},
  {0xc06b423de97901f3, 0x3feed5d43dd85c56, 0xbc72d67cf22fced0},
  {0xc08d7f3edced45b5, 0xbfefac80c8750901, 0xbc8bd28a0fdff69f},
  {0xc09e26819aaa8e42, 0xbfe45626a2f25a0e, 0xbc84c669a02feb16},
  {0xc0c22710684e5f0b, 0xbfeecf1c7959d5a6, 0x3c8ad7cf075afb87},
  {0xc0e79d0c256fa64a, 0x3feed07eb7b7fb6d, 0xbc70a1a76b14ad96},
  {0xc0f2b4c36eb7b218, 0xbfb6ad46cdf54de4, 0xbc3daba420f8bb68},
  {0xc11fa8ab0c0ff35f, 0xbfc678d1306aac6b, 0x3c6c0e741a5b025f},
  {0xc122f77fd453a526, 0xbfdec53575819d07, 0x3c6cece3d83bfa0a},
  {0xc12645d7d6230720, 0x3fa330bf486cc1dd, 0x3c0a8a484630ce0b},
  {0xc12f8039de31e7f1, 0xbfd90cbcc97fbe5f, 0xbc76561a89144fe4},
  {0xc15442eec4b3a948, 0x3fe2deb948ef9ca8, 0x3c8a149f00757ca0},
  {0xc1671041ef36d86d, 0x3feffa34bf4da16e, 0xbc8d06ce88759272},
  {0xc183fd832b29c7a7, 0x3fef0fae5a3e6a0f, 0xbc71e0eae3c05033},
  {0xc1a921fb54442d18, 0x3e41a62633145c07, 0xbad6b537a90b53ce},
};
/* x (single), its sine and its cosine, both as the nearest double */
static const uint64_t singles[][3] = {
  {0x00000000, 0x0000000000000000, 0x3ff0000000000000},
  {0x00000001, 0x36a0000000000000, 0x3ff0000000000000},
  {0x21800000, 0x3c30000000000000, 0x3ff0000000000000},
  {0x3089705f, 0x3e112e0be0000000, 0x3ff0000000000000},
  {0x31800000, 0x3e30000000000000, 0x3ff0000000000000},
  {0x31ffffff, 0x3e3fffffe0000000, 0x3ff0000000000000},
  {0x32000000, 0x3e40000000000000, 0x3ff0000000000000},
  {0x3f000000, 0x3fdeaee8744b05f0, 0x3fec1528065b7d50},
  {0x3f490fda, 0x3fe6a09e582aa394, 0x3fe6a09e74d3d3fc},
  {0x3f490fdb, 0x3fe6a09e6ecb41fe, 0x3fe6a09e5e333598},
  {0x3f490fdc, 0x3fe6a09e856be051, 0x3fe6a09e4792971e},
  {0x3f56847d, 0x3fe7c8f1c7cae260, 0x3fe5684b323d9e71},
  {0x3f74e649, 0x3fea26fcea2041ed, 0x3fe270ce1831b09b},
  {0x3f800000, 0x3feaed548f090cee, 0x3fe14a280fb5068c},
  {0x3f90a80e, 0x3fecf164e73f2725, 0x3fdb4c7d030f3e79},
  {0x3fa8432c, 0x3feef484188c1b70, 0x3fd0388bd9a9a2de},
  {0x3fc90fd8, 0x3feffffffffffe44, 0x3e95110b4611a5c5},
  {0x3fc90fda, 0x3fefffffffffffe6, 0x3e74442d18469893},
  {0x3fc90fdb, 0x3feffffffffffff7, 0xbe6777a5cf72cecc},
  {0x3fc90fdc, 0x3fefffffffffff88, 0xbe85dde973dcb398},
  {0x40159d3b, 0x3fe70aa17da32abd, 0xbfe634a148adb5bf},
  {0x4016cbe3, 0x3fe6a09ebebe4089, 0xbfe6a09e0e4035b8},
  {0x4016cbe4, 0x3fe6a09e643bc79b, 0xbfe6a09e68c2affe},
  {0x4016cbe5, 0x3fe6a09e09b94d42, 0xbfe6a09ec34528da},
  {0x4017580b, 0x3fe66edb260db84f, 0xbfe6d1f524209cfb},
  {0x40400000, 0x3fc210386db6d55b, 0xbfefae04be85e5d2},
  {0x404177e7, 0x3fbe4d934cbabb7e, 0xbfefc667caf8c437},
  {0x40426e81, 0x3fba79432f15bb57, 0xbfefd4142a518cae},
  {0x40490fd8, 0x3ea5110b4611a4a1, 0xbfeffffffffff911},
  {0x40490fda, 0x3e84442d18469883, 0xbfefffffffffff99},
  {0x40490fdb, 0xbe7777a5cf72cec6, 0xbfefffffffffffde},
  {0x40490fdc, 0xbe95dde973dcb347, 0xbfeffffffffffe22},
  {0x404ad853, 0xbf9c8693fe2a5666, 0xbfeffcd220734c7f},
  {0x406c6fe4, 0xbfe0ccf32a880bb6, 0xbfeb3c2311e876dd},
  {0x406c8952, 0xbfe0d7c423cb18d3, 0xbfeb3573fc772045},
  {0x4096cbe3, 0xbfeffffffffffc33, 0xbe9f3321d234f136},
  {0x4096cbe4, 0xbfefffffffffffff, 0x3e499bc5b961b1ad},
  {0x4096cbe5, 0xbfeffffffffffbcc, 0x3ea0666f16e5860f},
  {0x40984955, 0xbfeff71f02a8b5c9, 0x3fa7d4dbe5e4daed},
  {0x40c90fda, 0xbe94442d18469842, 0x3feffffffffffe65},
  {0x40c90fdb, 0x3e8777a5cf72cead, 0x3fefffffffffff76},
  {0x40c90fdc, 0x3ea5dde973dcb200, 0x3feffffffffff887},
  {0x40fb53d0, 0x3feffffffffff954, 0x3ea4aa9c2f2c1df0},
  {0x40fb53d1, 0x3fefffffffffffa9, 0x3e82aa70bcb07d6d},
  {0x40fb53d2, 0x3feffffffffffdfe, 0xbe96aac7a1a7c0c8},
  {0x410af6ab, 0x3fe59114efa4b3a1, 0xbfe7a3fc1b8821be},
  {0x4116cbe4, 0xbe599bc5b961b1ac, 0xbfeffffffffffffd},
  {0x41490fda, 0xbea4442d1846973e, 0x3feffffffffff995},
  {0x41490fdb, 0x3e9777a5cf72ce48, 0x3feffffffffffdd9},
  {0x41490fdc, 0x3eb5dde973dcace5, 0x3fefffffffffe21d},
  {0x415fef51, 0x3fefae6cf5495345, 0x3fc204c862dc1500},
  {0x4196cbe4, 0x3e699bc5b961b1aa, 0x3feffffffffffff6},
  {0x41b323ff, 0xbfd901c486ec28c3, 0xbfed74c5068cdd16},
  {0x435732f8, 0x3fefffffffffffdb, 0x3e787c21fdc7a9bc},
  {0x437ce5f1, 0x3ff0000000000000, 0xbe31fa3bb9a07e78},
  {0x43fce5f1, 0xbe41fa3bb9a07e78, 0xbff0000000000000},
  {0x440132b0, 0x3feffffffffff80e, 0xbea68c4179a8ba97},
  {0x447ce5f1, 0x3e51fa3bb9a07e78, 0x3fefffffffffffff},
  {0x448132b0, 0xbeb68c4179a8b4fe, 0xbfefffffffffe039},
  {0x44ac32d4, 0x3feffffffffffe57, 0xbe949c60f589cec8},
  {0x44e1ff92, 0xbfefffffffffffba, 0x3e80bc9fed4bf474},
  {0x44fce5f1, 0x3e61fa3bb9a07e77, 0x3feffffffffffffb},
  {0x450be628, 0x3feffffffffffff1, 0x3e6efe0841eed50e},
  {0x454064d7, 0xbfdc50d42d344ced, 0x3fecb298c66055c0},
  {0x45673bf2, 0xbfebc0271d429c45, 0x3fdfde66ae961431},
  {0x458be628, 0x3e7efe0841eed4ff, 0xbfefffffffffffc4},
  {0x464353a6, 0xbfdf84d892b7d9f7, 0xbfebd9ad545e1d8d},
  {0x46977ef5, 0x3feffffb3436fd2a, 0x3f618516651d85d3},
  {0x46977ef6, 0x3feffffff6c28117, 0x3f285174509d53c4},
  {0x46977ef7, 0x3feffffcb94e31fe, 0xbf5cf5d0789f552c},
  {0x4718ae20, 0xbfeffffffffffdb0, 0x3e9855345a876c73},
  {0x474d246f, 0x3fefffffffffffff, 0xbe516ae29144d3b2},
  {0x475ea134, 0xbfefffffffffffd4, 0xbe7aa34f9d9da01a},
  {0x47cd246f, 0xbe616ae29144d3b1, 0xbfeffffffffffffb},
  {0x4815317b, 0xbfef99ddc0123b2a, 0xbfc4262f04d0a8db},
  {0x48157c22, 0x3fefffffffffff87, 0xbe860719177139d0},
  {0x484d246f, 0x3e716ae29144d3af, 0x3fefffffffffffed},
  {0x4882665e, 0xbfeffffffffffffb, 0xbe6270da18b198e7},
  {0x48bd5247, 0x3fed07f3c5e7f64c, 0x3fdaec0285297fbf},
  {0x48dae4ee, 0x3fd979a33a604c1a, 0xbfed5b0beb05ebd3},
  {0x4902665e, 0x3e7270da18b198e4, 0xbfefffffffffffeb},
  {0x4982665e, 0xbe8270da18b198d8, 0x3fefffffffffffab},
  {0x49c90fe6, 0x3fefa40f45c8eec8, 0x3fc31f8b826271ab},
  {0x49c90fe7, 0x3feffd72af5c1299, 0x3f998edb7e115e94},
  {0x49c90fe8, 0x3fefd70aefc5dbb2, 0xbfb9912f9d692722},
  {0x4a02665e, 0xbe9270da18b198a7, 0x3feffffffffffeac},
  {0x4a2562ae, 0x3feffffffffffffe, 0xbe54823bba96de73},
  {0x4a93e486, 0x3feffffffffffeda, 0x3e9128b65d082acc},
  {0x4aa29d2b, 0x3fd55135c31d2201, 0xbfee2c386368a142},
  {0x4aa562ae, 0xbe64823bba96de72, 0xbfeffffffffffff9},
  {0x4b2562ae, 0x3e74823bba96de6d, 0x3fefffffffffffe6},
  {0x4b895ad1, 0x3fd5847bcf938217, 0x3fee231db6e889e4},
  {0x4ba10324, 0xbfefffffffffffa6, 0xbe82efbfee1f2f1a},
  {0x4bf3b47b, 0xbfefffffffffffed, 0xbe715d4421a77fe0},
  {0x4c2332e9, 0xbfefffffffffffff, 0x3e4927bcc77af479},
  {0x4c2be7a3, 0xbfeedf0eaa71135d, 0xbfd0d906cbc99c3f},
  {0x4ca332e9, 0xbe5927bcc77af478, 0xbfeffffffffffffe},
  {0x4cc90fda, 0x3fee03818729d849, 0x3fd63276da095128},
  {0x4cc90fdb, 0x3fca742f2afa769e, 0xbfef4f23ad62847b},
  {0x4cc90fdc, 0xbfeff02eb77d1720, 0xbfafcd3770b93a92},
  {0x4ccb73b2, 0x3fefffffffffffc2, 0x3e7f9590aa5fa124},
  {0x4d2332e9, 0x3e6927bcc77af476, 0x3feffffffffffff6},
  {0x4d490fd9, 0xbfeaef2b004be66d, 0x3fe1474b0e51c102},
  {0x4d490fda, 0x3fe4d1be00be3803, 0xbfe84d267f8832bc},
  {0x80000000, 0x8000000000000000, 0x3ff0000000000000},
  {0x80800000, 0xb810000000000000, 0x3ff0000000000000},
  {0xb2000000, 0xbe40000000000000, 0x3ff0000000000000},
  {0xbea11c9a, 0xbfd3cee9b6498b9d, 0x3fee6dc1f6659300},
  {0xbea98c03, 0xbfd4cee2b32595cd, 0x3fee42ee47f4cba8},
  {0xbef2a350, 0xbfdd3508a9f815dc, 0x3fec7931c53565b8},
  {0xbefdca44, 0xbfde70c674f88c71, 0x3fec260a821cee2e},
  {0xbf64145c, 0xbfe8e297e69bdfc3, 0x3fe41e2f53ba3c9e},
  {0xbf800000, 0xbfeaed548f090cee, 0x3fe14a280fb5068c},
  {0xbf9b3fda, 0xbfedf8e178e716b7, 0x3fd66b9ac118dc0a},
  {0xbfc90fda, 0xbfefffffffffffe6, 0x3e74442d18469893},
  {0xbfc90fdb, 0xbfeffffffffffff7, 0xbe6777a5cf72cecc},
  {0xbfc90fdc, 0xbfefffffffffff88, 0xbe85dde973dcb398},
  {0xbfdca633, 0xbfefa0458663de6a, 0xbfc382cc4cff099d},
  {0xbfdecbae, 0xbfef8a31f0522322, 0xbfc5a1213c3e54f5},
  {0xc0259aea, 0xbfe0d5d77a07bdfc, 0xbfeb36a4dc788088},
  {0xc03d8125, 0xbfc6fd4f2805caba, 0xbfef7ac9a9e04556},
  {0xc03e45fa, 0xbfc579a1982a78d6, 0xbfef8be1befe589f},
  {0xc045d5ba, 0xbfa9ce3838ea02b7, 0xbfeff59699fbf4c4},
  {0xc06fb1d1, 0x3fe22a19993ec485, 0xbfea5849fb89ed75},
  {0xc0715725, 0x3fe2d5fa76ceef4e, 0xbfe9de7db99c15b3},
  {0xc11b64ac, 0x3fd222a2fe0bf277, 0xbfeeb03acdcdfb6c},
  {0xc31d1462, 0x3ee9d5433af458e6, 0x3feffffffff5929d},
  {0xc31d1463, 0xbec8aaf314233c0c, 0x3fefffffffff67e0},
  {0xc31d1464, 0xbef3155e627fe618, 0x3fefffffffe93d23},
  {0xc35a11ef, 0x3feed5d1b589a144, 0xbfd11c2cbf769bf5},
  {0xc46bf9f7, 0xbfefac82889aea5c, 0x3fc23a5bbb393a67},
  {0xc4f1340d, 0xbfe4564794d057da, 0x3fe8b4d554b83199},
  {0xc6113883, 0xbfeece8cbb1fe875, 0x3fd1503e897e86b1},
  {0xc73ce861, 0x3feed1f5915c9dd8, 0x3fd137e7baa27e00},
  {0xc795a61b, 0xbfb797cb3c49a52f, 0xbfefdd22f9ca9d32},
  {0xc8fd4558, 0xbfc7f4686fa87f40, 0xbfef6f43a7734f72},
  {0xc917bbff, 0xbfdd7ba6f8066ae5, 0xbfec66fa01671f44},
  {0xc9322ebf, 0x3f92a996699da1b6, 0x3feffea3af1985d2},
  {0xc97c01cf, 0xbfd941d9d9d305d5, 0x3fed6716944caaa0},
  {0xcaa21776, 0x3fe0ec12c82db745, 0xbfeb28d769ce3c37},
  {0xcb38820f, 0x3fecfb4586057b5e, 0xbfdb2271d3ce9501},
  {0xcc1fec19, 0x3fd9fe05d7be8264, 0xbfed3dfa3d296709},
  {0xcd490fda, 0xbfe4d1be00be3803, 0xbfe84d267f8832bc},
};

#define COUNT(a) (sizeof(a) / sizeof(a)[0])
#define CALL_AT UINT64_C(0x1234)

static int failures;
static guest_cpu cpu;

static void expect(int ok, const char *what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok)
    failures++;
}

/* fn with x in v0, other bits everywhere else: returns v0's low half; only v0 may change, and its high half is 0. */
static uint64_t call(void (*fn)(guest_cpu *, uint64_t), uint64_t x)
{
  static guest_cpu before;
  memset(&cpu, 0x5a, sizeof cpu);
  cpu.v[0][0] = x;
  before = cpu;
  fn(&cpu, CALL_AT);
  const uint64_t y = cpu.v[0][0];
  int same = cpu.v[0][1] == 0;
  cpu.v[0][0] = before.v[0][0];
  cpu.v[0][1] = before.v[0][1];
  same = same && !memcmp(&cpu, &before, sizeof cpu);
  if (!same)
    expect(0, "a call changes only v0 and zeroes its high half");
  return y;
}

/* 2^e as a double, -1074 <= e <= 1023. */
static double power(int e)
{
  return g_hd(e < -1022 ? UINT64_C(1) << (e + 1074) : (uint64_t)(e + 1023) << 52);
}

/* The unit in the last place at the double v, of a type with 53 or 24 bits and smallest exponent least. */
static double unit(double v, int bits, int least)
{
  int e = (int)(g_bd(v) >> 52 & 0x7ff) - 1023 - (bits - 1);
  return power(e < least ? least : e);
}

static double magnitude(double v)
{
  return v < 0 ? -v : v;
}

static uint64_t fnv(uint64_t h, uint64_t v, int bytes)
{
  for (int i = 0; i < bytes; i++)
    h = (h ^ (v >> 8 * i & 0xff)) * UINT64_C(1099511628211);
  return h;
}

/* The worst error in thousandths of a unit, rounded up, so no float is printed. */
static void report(const char *name, size_t n, double worst, size_t near, uint64_t hash)
{
  const unsigned milli = (unsigned)(worst * 1000.0) + (worst * 1000.0 > (double)(unsigned)(worst * 1000.0));
  printf("%s: %u inputs, worst error %u.%03u units", name, (unsigned)n, milli / 1000, milli % 1000);
  if (near)
    printf(", %u more within 2^-60 near a zero", (unsigned)near);
  printf(", results %016llx\n", (unsigned long long)hash);
}

static void check_sin(void)
{
  double worst = 0;
  size_t near = 0;
  uint64_t hash = UINT64_C(14695981039346656037);
  int ok = 1;
  for (size_t i = 0; i < COUNT(sines); i++) {
    const uint64_t y = call(rt_c_sin, sines[i][0]);
    const double r = g_hd(sines[i][1]);
    const double off = magnitude((g_hd(y) - r) - g_hd(sines[i][2])); /* y - r is exact: they are close */
    const double units = off / unit(r, 53, -1074);
    hash = fnv(hash, y, 8);
    if (units <= 1.0) {
      worst = units > worst ? units : worst;
    } else if (off <= 0x1p-60) {
      near++;
    } else {
      ok = 0;
      printf("     sin of 0x%016llx gives 0x%016llx, not 0x%016llx\n", (unsigned long long)sines[i][0],
             (unsigned long long)y, (unsigned long long)sines[i][1]);
    }
    if ((sines[i][0] << 1) == 0 && y != sines[i][0])
      ok = 0; /* a zero keeps its sign */
    if (call(rt_c_sin, sines[i][0] ^ UINT64_C(1) << 63) != (y ^ UINT64_C(1) << 63))
      ok = 0; /* odd, to the last bit */
  }
  report("sin", COUNT(sines), worst, near, hash);
  expect(ok, "sin is within 1 unit in the last place, or 2^-60 near a zero, and odd");
}

/* column 1: sinf, 2: cosf */
static void check_single(void (*fn)(guest_cpu *, uint64_t), int column, const char *name, const char *what)
{
  double worst = 0;
  uint64_t hash = UINT64_C(14695981039346656037);
  int ok = 1;
  for (size_t i = 0; i < COUNT(singles); i++) {
    const uint32_t sign = 0x80000000u, x = (uint32_t)singles[i][0];
    const uint64_t y = call(fn, UINT64_C(0xdeadbeef00000000) | x);
    const double r = g_hd(singles[i][column]);
    const double units = magnitude((double)g_hf((uint32_t)y) - r) / unit(r, 24, -149);
    hash = fnv(hash, y, 4);
    if (units <= 1.0) {
      worst = units > worst ? units : worst;
    } else {
      ok = 0;
      printf("     %s of 0x%08x gives 0x%08x\n", name, (unsigned)x, (unsigned)y);
    }
    if (y >> 32 || (column == 1 && (x << 1) == 0 && y != x))
      ok = 0;
    if (call(fn, x ^ sign) != (column == 1 ? y ^ sign : y))
      ok = 0;
  }
  report(name, COUNT(singles), worst, 0, hash);
  expect(ok, what);
}

static void check_special(void)
{
  static const uint64_t d[][2] = {{0x7ff8000000000000, 0x7ff8000000000000}, {0xfff8000000001234, 0xfff8000000001234},
                                  {0x7ff0000000000001, 0x7ff8000000000001}, {0xfff4000000005678, 0xfffc000000005678},
                                  {0x7ff0000000000000, 0x7ff8000000000000}, {0xfff0000000000000, 0x7ff8000000000000}};
  static const uint32_t s[][2] = {{0x7fc00000, 0x7fc00000}, {0xffc01234, 0xffc01234}, {0x7f800001, 0x7fc00001},
                                  {0xffa05678, 0xffe05678}, {0x7f800000, 0x7fc00000}, {0xff800000, 0x7fc00000}};
  int ok = 1;
  for (size_t i = 0; i < COUNT(d); i++)
    ok = ok && call(rt_c_sin, d[i][0]) == d[i][1];
  for (size_t i = 0; i < COUNT(s); i++)
    ok = ok && call(rt_c_sinf, s[i][0]) == s[i][1] && call(rt_c_cosf, s[i][0]) == s[i][1];
  expect(ok, "a NaN gives itself, quiet; an infinity gives the default NaN");
}

/* Whether fn(x) ends a child with exit 3 and says want on stderr. */
static int stops(void (*fn)(guest_cpu *, uint64_t), uint64_t x, const char *want)
{
  int fds[2], status = 0;
  char said[256];
  size_t n = 0;
  ssize_t k;
  fflush(stdout);
  if (pipe(fds))
    return 0;
  const pid_t pid = fork();
  if (pid == 0) {
    dup2(fds[1], 2);
    call(fn, x);
    _exit(0);
  }
  close(fds[1]);
  while (n < sizeof said - 1 && (k = read(fds[0], said + n, sizeof said - 1 - n)) > 0)
    n += (size_t)k;
  said[n] = 0;
  close(fds[0]);
  return pid > 0 && waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 3 &&
         !strcmp(said, want);
}

static void check_range(void)
{
#define BEYOND " of a number beyond 2^27 * pi/2 at 0x1234 is not supported\n"
  /* The end of the range is in the tables; the next number up is not in the range, nor is the largest one. */
  const uint64_t d = g_bd(RT_M_MAX) + 1;
  uint32_t f = g_bf((float)RT_M_MAX);
  if ((double)g_hf(f) <= RT_M_MAX)
    f++;
  expect(stops(rt_c_sin, d, "recomp: sin" BEYOND) && stops(rt_c_sin, d | UINT64_C(1) << 63, "recomp: sin" BEYOND) &&
             stops(rt_c_sin, UINT64_C(0x7fefffffffffffff), "recomp: sin" BEYOND),
         "sin beyond the range stops");
  expect(stops(rt_c_sinf, f, "recomp: sinf" BEYOND) && stops(rt_c_sinf, 0xff7fffff, "recomp: sinf" BEYOND),
         "sinf beyond the range stops");
  expect(stops(rt_c_cosf, f, "recomp: cosf" BEYOND) && stops(rt_c_cosf, 0xff7fffff, "recomp: cosf" BEYOND),
         "cosf beyond the range stops");
}

static void check_rand(void)
{
  static const uint32_t first[] = {1481765933, 1085377743, 1270216262, 1191391529, 812669700, 553475508, 445349752, 1344887256}, last = 760913949;
  int ok = 1;
  uint32_t v = 0;
  for (unsigned i = 0; i < 1000; i++) {
    memset(&cpu, 0x5a, sizeof cpu);
    rt_c_rand(&cpu, CALL_AT);
    v = (uint32_t)cpu.x[0];
    ok = ok && cpu.x[0] <= 0x7fffffff && (i >= COUNT(first) || v == first[i]);
  }
  expect(ok && v == last, "rand gives newlib's first 8 values and its 1000th");
}

int main(void)
{
  check_sin();
  check_single(rt_c_sinf, 1, "sinf", "sinf is within 1 unit in the last place, and odd");
  check_single(rt_c_cosf, 2, "cosf", "cosf is within 1 unit in the last place, and even");
  check_special();
  check_range();
  check_rand();
  return failures != 0;
}
