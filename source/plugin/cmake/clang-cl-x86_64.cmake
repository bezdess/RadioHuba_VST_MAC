# Cross-compile for Windows x64 with clang-cl + the xwin MSVC CRT / Windows SDK.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)

set(_LLVM_BIN "/workspace/toolchains/glytc/bin")
set(CMAKE_C_COMPILER   "${_LLVM_BIN}/clang-cl")
set(CMAKE_CXX_COMPILER "${_LLVM_BIN}/clang-cl")
set(CMAKE_LINKER       "${_LLVM_BIN}/lld-link")
set(CMAKE_AR           "${_LLVM_BIN}/llvm-lib")
set(CMAKE_RC_COMPILER  "${_LLVM_BIN}/llvm-rc")
set(CMAKE_MT           "${_LLVM_BIN}/llvm-mt")

set(XWIN_DIR "/workspace/xwin-sdk")

set(_XWIN_CL_FLAGS "-fuse-ld=lld-link /vctoolsdir ${XWIN_DIR}/crt /winsdkdir ${XWIN_DIR}/sdk -Wno-nonportable-include-path")
set(CMAKE_C_FLAGS_INIT "${_XWIN_CL_FLAGS}")
set(CMAKE_CXX_FLAGS_INIT "${_XWIN_CL_FLAGS}")

set(_XWIN_LINK "/libpath:${XWIN_DIR}/crt/lib/x86_64 /libpath:${XWIN_DIR}/sdk/lib/um/x86_64 /libpath:${XWIN_DIR}/sdk/lib/ucrt/x86_64")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${_XWIN_LINK}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${_XWIN_LINK}")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "${_XWIN_LINK}")
set(CMAKE_STATIC_LINKER_FLAGS_INIT "")

# Static CRT so the plugin does not need vcruntime140.dll beside the DAW.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

set(CMAKE_RC_FLAGS "-DWIN32 /I${XWIN_DIR}/sdk/include/um /I${XWIN_DIR}/sdk/include/shared /I${XWIN_DIR}/sdk/include/ucrt /I${XWIN_DIR}/crt/include")
