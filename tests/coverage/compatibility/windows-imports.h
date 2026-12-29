/* MinGW also provides static versions of these functions. Select the actual
 * MSVCRT import slots, preserving the prototypes from the system headers. */
#include <stdlib.h>
#include <math.h>
#include <wchar.h>
#undef strtod
#undef wcstod
#define IMPORT(name) extern __typeof__(name) *__imp_##name
IMPORT(strtod);
IMPORT(wcstod);
IMPORT(frexp);
IMPORT(modf);
IMPORT(modff);
IMPORT(sin);
IMPORT(cos);
IMPORT(tan);
IMPORT(asin);
IMPORT(acos);
IMPORT(atan);
IMPORT(sinh);
IMPORT(cosh);
IMPORT(tanh);
IMPORT(exp);
IMPORT(log);
IMPORT(log10);
IMPORT(sqrt);
IMPORT(fabs);
IMPORT(floor);
IMPORT(ceil);
IMPORT(atan2);
IMPORT(fmod);
IMPORT(pow);
IMPORT(sinf);
IMPORT(cosf);
IMPORT(tanf);
IMPORT(asinf);
IMPORT(acosf);
IMPORT(atanf);
IMPORT(sinhf);
IMPORT(coshf);
IMPORT(expf);
IMPORT(logf);
IMPORT(log10f);
IMPORT(sqrtf);
IMPORT(floorf);
IMPORT(ceilf);
IMPORT(atan2f);
IMPORT(fmodf);
IMPORT(powf);
IMPORT(ldexp);
#undef IMPORT

#define strtod (*__imp_strtod)
#define wcstod (*__imp_wcstod)
#define frexp (*__imp_frexp)
#define modf (*__imp_modf)
#define modff (*__imp_modff)
#define sin (*__imp_sin)
#define cos (*__imp_cos)
#define tan (*__imp_tan)
#define asin (*__imp_asin)
#define acos (*__imp_acos)
#define atan (*__imp_atan)
#define sinh (*__imp_sinh)
#define cosh (*__imp_cosh)
#define tanh (*__imp_tanh)
#define exp (*__imp_exp)
#define log (*__imp_log)
#define log10 (*__imp_log10)
#define sqrt (*__imp_sqrt)
#define fabs (*__imp_fabs)
#define floor (*__imp_floor)
#define ceil (*__imp_ceil)
#define atan2 (*__imp_atan2)
#define fmod (*__imp_fmod)
#define pow (*__imp_pow)
#define sinf (*__imp_sinf)
#define cosf (*__imp_cosf)
#define tanf (*__imp_tanf)
#define asinf (*__imp_asinf)
#define acosf (*__imp_acosf)
#define atanf (*__imp_atanf)
#define sinhf (*__imp_sinhf)
#define coshf (*__imp_coshf)
#define expf (*__imp_expf)
#define logf (*__imp_logf)
#define log10f (*__imp_log10f)
#define sqrtf (*__imp_sqrtf)
#define floorf (*__imp_floorf)
#define ceilf (*__imp_ceilf)
#define atan2f (*__imp_atan2f)
#define fmodf (*__imp_fmodf)
#define powf (*__imp_powf)
#define ldexp (*__imp_ldexp)
