#ifndef MEC_OPT_H
#define MEC_OPT_H

#include "base.h"

#define $opt(T)     \
  struct            \
  {                 \
    bool has_value; \
    T    value;     \
  }
#define $opt_some(...) { .has_value = true, .value = __VA_ARGS__ }
#define $opt_none()    { .has_value = false }
#define $opt_set(opt, ...)           \
  do                                 \
    {                                \
      (opt).has_value = true;        \
      (opt).value     = __VA_ARGS__; \
    }                                \
  while(0)
#define $opt_unset(opt)        \
  do                           \
    {                          \
      (opt).has_value = false; \
    }                          \
  while(0)
#define $opt_is_some(opt) ((opt).has_value)
#define $opt_is_none(opt) (!(opt).has_value)

#endif // MEC_OPT_H
