# Toolchain devkitARM + libctru para homebrew de 3DS, com CMake nativo do Windows.
#
# Usado no lugar do 3DS.cmake do devkitPro porque aquele arquivo aborta de
# proposito quando o CMake hospedeiro e nativo do Windows (exige o cmake do
# MSYS). Aqui os caminhos e flags do padrao devkitPro sao escritos direto.
#
# Uso:
#   cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=.../3ds-toolchain.cmake <dir>

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR armv6k)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

if(DEFINED ENV{DEVKITPRO})
    set(DEVKITPRO "$ENV{DEVKITPRO}")
else()
    set(DEVKITPRO "C:/msys64/opt/devkitpro")
endif()

set(DEVKITARM "${DEVKITPRO}/devkitARM")
set(LIBCTRU   "${DEVKITPRO}/libctru")

set(CMAKE_C_COMPILER   "${DEVKITARM}/bin/arm-none-eabi-gcc.exe")
set(CMAKE_CXX_COMPILER "${DEVKITARM}/bin/arm-none-eabi-g++.exe")
set(CMAKE_ASM_COMPILER "${DEVKITARM}/bin/arm-none-eabi-gcc.exe")
set(CMAKE_AR           "${DEVKITARM}/bin/arm-none-eabi-ar.exe")
set(CMAKE_RANLIB       "${DEVKITARM}/bin/arm-none-eabi-ranlib.exe")
set(CMAKE_STRIP        "${DEVKITARM}/bin/arm-none-eabi-strip.exe")

set(CTR_ARCH_FLAGS "-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft")

set(CMAKE_C_FLAGS_INIT   "${CTR_ARCH_FLAGS} -D__3DS__ -DARM11 -I${LIBCTRU}/include")
set(CMAKE_CXX_FLAGS_INIT "${CTR_ARCH_FLAGS} -D__3DS__ -DARM11 -I${LIBCTRU}/include")

# Nova lib (libctru) embutida em libctru.a; 3dsx.specs mora no devkitARM.
set(CMAKE_EXE_LINKER_FLAGS_INIT "-specs=3dsx.specs ${CTR_ARCH_FLAGS} -L${LIBCTRU}/lib")
set(CMAKE_C_STANDARD_LIBRARIES   "-lctru -lm")
set(CMAKE_CXX_STANDARD_LIBRARIES "-lctru -lm")
