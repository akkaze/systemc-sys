//! 构建脚本：定位 SystemC 库，编译 C++ 门面层，并输出链接参数。
//!
//! 查找顺序：
//! 1. `SYSTEMC_HOME`（可配合 `SYSTEMC_INCLUDE_DIR` / `SYSTEMC_LIB_DIR`）；
//! 2. 仓库内 `third_party/systemc` 子仓（用 CMake 构建静态库）；
//! 3. 系统安装的 SystemC（pkg-config `systemc`）。

use std::env;
use std::path::{Path, PathBuf};

/// 门面层的 C++ 源文件，按职责拆分，逐个交给 cc 编译。
const SHIM_SOURCES: &[&str] = &[
    "shim/systemc_kernel.cpp",
    "shim/systemc_module.cpp",
    "shim/systemc_signal.cpp",
    "shim/systemc_clock_event.cpp",
    "shim/systemc_port.cpp",
    "shim/systemc_fifo.cpp",
    "shim/systemc_sync.cpp",
    "shim/systemc_tlm.cpp",
    "shim/systemc_tlm_extension.cpp",
    "shim/systemc_tlm_custom.cpp",
    "shim/systemc_analysis.cpp",
    "shim/systemc_hierarchy.cpp",
    "shim/systemc_interop.cpp",
];

fn main() {
    println!("cargo:rerun-if-changed=shim/systemc_shim_internal.h");
    println!("cargo:rerun-if-changed=shim/systemc_shim.h");
    println!("cargo:rerun-if-changed=shim/systemc_tlm_extension.hpp");
    for source in SHIM_SOURCES {
        println!("cargo:rerun-if-changed={source}");
    }
    println!("cargo:rerun-if-env-changed=SYSTEMC_HOME");
    println!("cargo:rerun-if-env-changed=SYSTEMC_INCLUDE_DIR");
    println!("cargo:rerun-if-env-changed=SYSTEMC_LIB_DIR");
    println!(
        "cargo:shim_include={}",
        PathBuf::from(env::var_os("CARGO_MANIFEST_DIR").expect("缺少 CARGO_MANIFEST_DIR"))
            .join("shim")
            .display()
    );

    let mut include_dirs: Vec<PathBuf> = Vec::new();
    let mut link_dirs: Vec<PathBuf> = Vec::new();
    let mut need_systemc_link = true;

    if let Ok(home) = env::var("SYSTEMC_HOME") {
        let home = PathBuf::from(home);
        let include = env::var("SYSTEMC_INCLUDE_DIR")
            .map(PathBuf::from)
            .unwrap_or_else(|_| home.join("include"));
        if !include.is_dir() {
            panic!(
                "systemc-sys: SYSTEMC_HOME={} 下找不到头文件目录 {}",
                home.display(),
                include.display()
            );
        }
        include_dirs.push(include);

        let lib_dir = env::var("SYSTEMC_LIB_DIR")
            .map(PathBuf::from)
            .ok()
            .or_else(|| {
                ["lib", "lib64", "lib-linux64", "lib-linux"]
                    .iter()
                    .map(|dir| home.join(dir))
                    .find(|path| path.is_dir())
            });
        match lib_dir {
            Some(dir) => link_dirs.push(dir),
            None => panic!(
                "systemc-sys: 在 {} 下找不到 lib/lib64/lib-linux64 库目录，请设置 SYSTEMC_LIB_DIR",
                home.display()
            ),
        }
    } else if Path::new("third_party/systemc/CMakeLists.txt").exists() {
        // 子仓存在时优先从源码构建，保证与仓库锁定的 SystemC 版本一致。
        let prefix = cmake::Config::new("third_party/systemc")
            .define("BUILD_SHARED_LIBS", "OFF")
            .define("ENABLE_EXAMPLES", "OFF")
            .define("ENABLE_REGRESSION", "OFF")
            .define("BUILD_TESTING", "OFF")
            .define("CMAKE_CXX_STANDARD", "17")
            .define("CMAKE_POSITION_INDEPENDENT_CODE", "ON")
            .build();

        include_dirs.push(prefix.join("include"));
        let lib_dir = ["lib", "lib64"]
            .iter()
            .map(|dir| prefix.join(dir))
            .find(|path| path.is_dir())
            .unwrap_or_else(|| {
                panic!(
                    "systemc-sys: 构建 SystemC 后找不到库目录：{}",
                    prefix.display()
                )
            });
        link_dirs.push(lib_dir);
    } else {
        // 回退到系统安装的 SystemC。
        let library = pkg_config::Config::new()
            .cargo_metadata(true)
            .probe("systemc")
            .unwrap_or_else(|error| {
                panic!(
                    "systemc-sys: 未找到 SystemC。请设置 SYSTEMC_HOME，\
                     或安装 SystemC 开发包（pkg-config systemc），\
                     或初始化 third_party/systemc 子仓。原始错误：{error}"
                )
            });
        include_dirs.extend(library.include_paths);
        need_systemc_link = false;
    }

    // 通过 links = "systemc" 把 SystemC 与 shim 头文件路径传递给下游
    // 构建脚本，方便它们把自有 C++ 模型和原生扩展适配编译进同一二进制
    // （DEP_SYSTEMC_INCLUDE / LIBDIR / SHIM_INCLUDE）。
    if let Some(include) = include_dirs.first() {
        println!("cargo:include={}", include.display());
    }
    if let Some(lib) = link_dirs.first() {
        println!("cargo:libdir={}", lib.display());
    }

    let mut build = cc::Build::new();
    build
        .cpp(true)
        .std("c++17")
        .warnings(false)
        .flag_if_supported("-w")
        // SystemC 的 API 版本标记把编译器标准编进了符号名。预编译的
        // SystemC 2.x（如发行版仓库里的 C++14 构建）与这里的 C++17
        // 会因此链接失败，而两者 ABI 实际兼容（均为 C++11 及以上的
        // std::string 实现），所以关闭这项编译期检查。
        .define("SC_DISABLE_API_VERSION_CHECK", None);
    for source in SHIM_SOURCES {
        build.file(source);
    }
    for include in &include_dirs {
        build.include(include);
    }
    build.compile("systemc_shim");

    for dir in &link_dirs {
        println!("cargo:rustc-link-search=native={}", dir.display());
    }
    if need_systemc_link {
        println!("cargo:rustc-link-lib=dylib=systemc");
    }
    if cfg!(unix) {
        println!("cargo:rustc-link-lib=pthread");
    }
}
