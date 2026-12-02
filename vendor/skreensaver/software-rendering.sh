#!/bin/bash
PATHQT_OPENGL="software" QT_OPENGL_DLL="$(cygpath -w /ucrt64/bin/opengl32.dll)" GALLIUM_DRIVER="llvmpipe" LIBGL_ALWAYS_SOFTWARE=1 skreensaver.exe
