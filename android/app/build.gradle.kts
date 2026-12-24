import java.security.MessageDigest
import java.util.Properties

plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

// ---------------------------------------------------------------------------
// Configuration
//
// Paths are read from Gradle properties (-Pkey=value) or from
// android/local.properties (the machine-local file Android Studio manages;
// it is not committed). Gradle properties take precedence. See
// docs/android/README.md ("Building in Android Studio") for the setup.
//   openclonkDepsPrefix    prefix with the cross-built Android dependencies;
//                          defaults to android/build/android-deps and is
//                          built automatically on the first build
//                          (tools/android/build_dependencies.sh, requires bash)
//   openclonkNativeTools   NativeToolsExport.cmake of a host tools build;
//                          defaults to the export produced by the
//                          buildHostTools Gradle task
//   openclonkSdl3Sources   SDL3 source tree for the SDLActivity Java classes;
//                          defaults to the download of build_dependencies.sh
//   ndk.dir                NDK location for the dependency build;
//                          defaults to sdk.dir/ndk/<pinned version>
//
// Zero configuration: opening android/ and running the app builds everything
// (dependencies, host tools, game data, engine) automatically on the first
// build. The keys above only override the default locations.
// ---------------------------------------------------------------------------

val localProps = Properties().apply {
    val file = rootProject.file("local.properties")
    if (file.isFile) file.inputStream().use { load(it) }
}

fun config(key: String): String? =
    providers.gradleProperty(key).orNull
        ?: localProps.getProperty(key)?.takeIf { it.isNotBlank() }

val NDK_VERSION = "28.2.13676358"
val SDL3_VERSION = "3.4.22" // keep in sync with tools/android/build_dependencies.sh

val repoRoot = rootProject.projectDir.parentFile
val hostToolsDir = File(rootProject.projectDir, "build/host-tools")

val depsPrefix = config("openclonkDepsPrefix")
    ?: File(rootProject.projectDir, "build/android-deps").absolutePath
val nativeTools = config("openclonkNativeTools")
    ?: File(hostToolsDir, "NativeToolsExport.cmake").absolutePath

// The dependency build keeps its downloads and stamps inside the prefix, so
// an interrupted build resumes correctly and changing the prefix starts clean.
val depsWorkDir = File(depsPrefix, ".build")
val defaultSdl3Sources = File(depsWorkDir, "src/SDL3-$SDL3_VERSION")

// Resolved at execution time: the dependency build may only create the SDL3
// source tree while the build is already running. The second location keeps
// builds that used the previous default work directory working.
fun sdl3Sources(): String? =
    config("openclonkSdl3Sources")
        ?: listOf(defaultSdl3Sources, File(repoRoot, "build/android-deps/src/SDL3-$SDL3_VERSION"))
            .firstOrNull { it.isDirectory }?.absolutePath

fun findNdk(): String =
    config("ndk.dir")
        ?: System.getenv("ANDROID_NDK_ROOT")
        ?: localProps.getProperty("sdk.dir")?.let { File(it, "ndk/$NDK_VERSION").absolutePath }
        ?: System.getenv("ANDROID_HOME")?.let { File(it, "ndk/$NDK_VERSION").absolutePath }
        ?: System.getenv("ANDROID_SDK_ROOT")?.let { File(it, "ndk/$NDK_VERSION").absolutePath }
        ?: throw GradleException("NDK not found: set ndk.dir in android/local.properties or ANDROID_NDK_ROOT.")

// Sentinel files that must exist for every ABI; a partially completed
// dependency build (e.g. aborted) does not count as built and is resumed.
val depSentinels = listOf(
    "lib/libSDL3.so", "lib/libopenal.so", "lib/libcurl.so", "lib/libssl.so", "lib/libcrypto.so",
    "lib/libc++_shared.so", "lib/libfreetype.a", "lib/libharfbuzz.a", "lib/libpng.a", "lib/libjpeg.a",
    "lib/libogg.a", "lib/libvorbis.a", "lib/libvorbisfile.a",
    "include/freetype2", "include/harfbuzz/hb.h"
)

// The script writes its own checksum when it is done, so changed versions in
// it are noticed. (A prefix that was built by hand has no such file.)
fun depsCurrent(): Boolean {
    val built = File(depsPrefix, "dependencies.sha256")
    if (!built.isFile) return config("openclonkDepsPrefix") != null
    val script = File(repoRoot, "tools/android/build_dependencies.sh").readBytes()
    val sum = MessageDigest.getInstance("SHA-256").digest(script)
        .joinToString("") { eachByte -> "%02x".format(eachByte) }
    return built.readText().trim() == sum
}

fun depsBuilt(): Boolean =
    depsCurrent() && listOf("arm64-v8a", "x86_64").all { abi ->
        depSentinels.all { File(depsPrefix, "$abi/$it").exists() } &&
            (File(depsPrefix, "$abi/lib/libz.a").exists() || File(depsPrefix, "$abi/lib/libz.so").exists())
    }

fun runDepsBuild() {
    logger.lifecycle("OpenClonk: cross-building Android dependencies into $depsPrefix (one-time, takes a while)...")
    try {
        runProcess(
            "bash", File(repoRoot, "tools/android/build_dependencies.sh").absolutePath,
            env = mapOf(
                "ANDROID_NDK_ROOT" to findNdk(),
                "OC_ANDROID_PREFIX" to depsPrefix,
                "OC_DEPS_WORK" to depsWorkDir.absolutePath
            )
        )
    } catch (e: java.io.IOException) {
        throw GradleException(
            "Could not run bash to build the Android dependencies ($e).\n" +
            "On Windows, use WSL2 or Git Bash, or run tools/android/build_dependencies.sh manually with\n" +
            "ANDROID_NDK_ROOT and OC_ANDROID_PREFIX=$depsPrefix set. See docs/android/README.md."
        )
    }
}

fun runProcess(vararg args: String, cwd: File = repoRoot, env: Map<String, String> = emptyMap()) {
    // inheritIO() loses the child's output when Gradle runs in the daemon
    // (e.g. inside Android Studio), so stream it into the Gradle log and
    // attach the last lines to the exception if the command fails.
    val builder = ProcessBuilder(*args).directory(cwd).redirectErrorStream(true)
    builder.environment().putAll(env)
    val process = builder.start()
    val tail = ArrayDeque<String>()
    process.inputStream.bufferedReader().forEachLine { line ->
        logger.lifecycle(line)
        if (tail.size == 30) tail.removeFirst()
        tail.addLast(line)
    }
    val exit = process.waitFor()
    if (exit != 0) {
        throw GradleException(
            "Command failed (exit $exit): ${args.joinToString(" ")}\n\n" +
                "Last output lines:\n${tail.joinToString("\n")}"
        )
    }
}

fun findHostTool(name: String): File =
    hostToolsDir.walkTopDown()
        .firstOrNull { it.isFile && (it.name == name || it.name == "$name.exe") }
        ?: throw GradleException("Host tool '$name' not below $hostToolsDir; run the buildHostTools task first.")

android {
    namespace = "org.openclonk.app"
    compileSdk = 36
    ndkVersion = NDK_VERSION

    defaultConfig {
        applicationId = "org.openclonk.app"
        minSdk = 24
        targetSdk = 36
        versionCode = 33
        versionName = "9.0.32"

        externalNativeBuild {
            cmake {
                arguments += listOf(
                    "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
                    // Fail instead of building an app without sound
                    "-DAudio_TK=OpenAL",
                    "-DIMPORT_NATIVE_TOOLS=$nativeTools",
                    "-DOC_ANDROID_DEPS_PREFIX=$depsPrefix"
                )
                abiFilters += listOf("arm64-v8a", "x86_64")
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions {
        jvmTarget = "17"
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    packaging {
        jniLibs {
            // Engine and dependencies are loaded directly from the APK.
            useLegacyPackaging = true
        }
    }
}

// --- Prerequisite tasks -----------------------------------------------------

val buildHostTools by tasks.registering {
    group = "openclonk"
    description = "Builds the native host tools (c4group, oc-licenses-into-code) and their CMake export."
    doLast {
        runProcess(
            "cmake", "-S", repoRoot.absolutePath, "-B", hostToolsDir.absolutePath,
            "-DC4GROUP_TOOL_ONLY=ON", "-DCMAKE_BUILD_TYPE=Release"
        )
        runProcess(
            "cmake", "--build", hostToolsDir.absolutePath,
            "--target", "c4group", "oc-licenses-into-code"
        )
    }
}

val packGameData by tasks.registering {
    group = "openclonk"
    description = "Packs the game data into app assets (game-data.zip) with the host c4group."
    dependsOn(buildHostTools)
    inputs.dir(File(repoRoot, "planet"))
    inputs.file(File(repoRoot, "tools/android/pack_game_data.py"))
    outputs.file(File(projectDir, "src/main/assets/game-data.zip"))
    outputs.dir(File(projectDir, "src/main/assets/menu"))
    doLast {
        val python = listOf("python3", "python").firstOrNull {
            runCatching { ProcessBuilder(it, "--version").start().waitFor() }.getOrDefault(-1) == 0
        } ?: throw GradleException("python3 not found on PATH")
        runProcess(
            python, File(repoRoot, "tools/android/pack_game_data.py").absolutePath,
            "--c4group", findHostTool("c4group").absolutePath
        )
    }
}

val buildAndroidDeps by tasks.registering {
    group = "openclonk"
    description = "Cross-builds the Android dependencies with the NDK (runs automatically on the first build; requires bash)."
    doLast {
        runDepsBuild()
    }
}

val checkOpenClonkConfig by tasks.registering {
    group = "openclonk"
    description = "Builds missing prerequisites and validates the OpenClonk Android build configuration."
    dependsOn(buildHostTools)
    doLast {
        if (!depsBuilt()) {
            runDepsBuild()
        }
        if (!depsBuilt()) {
            throw GradleException(
                "Android dependencies are still missing below $depsPrefix after the build.\n" +
                "See docs/android/README.md or run the buildAndroidDeps task manually."
            )
        }
        val sdlJava = sdl3Sources()?.let { File(it, "android-project/app/src/main/java/org/libsdl/app") }
        if (sdlJava == null || !sdlJava.isDirectory) {
            throw GradleException(
                "SDL3 Java sources not found. Set openclonkSdl3Sources in android/local.properties\n" +
                "to an SDL3 $SDL3_VERSION source tree (the dependency build downloads one to\n" +
                "${defaultSdl3Sources.absolutePath})."
            )
        }
        if (!File(nativeTools).isFile) {
            throw GradleException("Native tools export not found: $nativeTools (run buildHostTools).")
        }
    }
}

// --- Packaging helpers ------------------------------------------------------

// Copy the prebuilt dependency shared libraries (<prefix>/<abi>/lib/*.so)
// into the APK.
val syncNativeLibs by tasks.registering {
    group = "openclonk"
    description = "Copies prebuilt Android dependency shared libraries into jniLibs."
    dependsOn(checkOpenClonkConfig)
    doLast {
        listOf("arm64-v8a", "x86_64").forEach { abi ->
            val libDir = File(depsPrefix, "$abi/lib")
            val outDir = File(projectDir, "src/main/jniLibs/$abi")
            if (libDir.isDirectory) {
                outDir.mkdirs()
                libDir.listFiles { f -> f.extension == "so" }?.forEach {
                    it.copyTo(File(outDir, it.name), overwrite = true)
                }
            }
        }
    }
}

// Copy SDL3's Android Java classes (SDLActivity et al.) from the pinned
// SDL3 source tree.
val syncSdlJava by tasks.registering {
    group = "openclonk"
    description = "Copies SDL3 Android Java sources into the app."
    dependsOn(checkOpenClonkConfig)
    doLast {
        val sources = sdl3Sources() ?: return@doLast
        val from = File(sources, "android-project/app/src/main/java/org/libsdl/app")
        val to = File(projectDir, "src/main/java/org/libsdl/app")
        if (from.isDirectory) {
            to.mkdirs()
            from.listFiles { f -> f.extension == "java" }?.forEach {
                it.copyTo(File(to, it.name), overwrite = true)
            }
        }
    }
}

tasks.named("preBuild") {
    dependsOn(checkOpenClonkConfig, packGameData, syncNativeLibs, syncSdlJava)
}

// The native CMake configure/build tasks must not run before the
// prerequisites (dependencies, host tools) exist - AGP does not order them
// after preBuild on its own.
tasks.matching { it.name.startsWith("configureCMake") || it.name.startsWith("buildCMake") }.configureEach {
    dependsOn(checkOpenClonkConfig)
}
