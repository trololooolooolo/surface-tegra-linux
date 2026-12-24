#!/usr/bin/env python3
# Mesa 22.2 emulates C11 threads on top of pthreads; glibc >= 2.41 declares once_flag/call_once
# in <stdlib.h> (C23), which collides. Rename Mesa's emulated pair.
import sys
p = sys.argv[1] + '/src/c11/threads.h'
s = open(p).read()
a = '#if defined(HAVE_THRD_CREATE)\n#include <threads.h>\n'
b = '''#if !defined(HAVE_THRD_CREATE) && defined(HAVE_PTHREAD)
#  undef ONCE_FLAG_INIT
#  define once_flag mesa_once_flag
#  define call_once mesa_call_once
#endif

''' + a
if 'mesa_once_flag' not in s:
    assert s.count(a) == 1
    open(p, 'w').write(s.replace(a, b))
