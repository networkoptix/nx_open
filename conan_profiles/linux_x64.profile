include(common/linux.profile)

[settings]
arch=x86_64
opencv*:build_type=RelWithDebInfo

[options]
# Static libtorch_cuda leads to relocation overflow (R_X86_64_PC32) when linked into large
# executables.
libtorch/*:shared=True
libtorch/*:cuda_arch_bin=7.5;8.0;8.6;8.9;9.0;10.0;12.0
opencv-static/*:cuda_arch_bin=5.0
opencv-static/*:cudawarping=True
opencv-static/*:with_cuda=True
qt/*:mysql=True
qt/*:psql=True
libnuma/*:shared=True

[tool_requires]
opencv-static/*:cuda-toolkit/12.8.1

[conf]
icu/*:tools.build:exelinkflags=["-static-libstdc++", "-static-libgcc"]
