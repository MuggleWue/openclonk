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
//   openclonkDepsPrefix    prefix with the cross-built Android dependencies
//                          (produced by tools/android/build_dependencies.sh
//                          or the buildAndroidDeps Gradle task)
//   openclonkNativeTools   NativeToolsExport.cmake of a host tools build;
//                          defaults to the export produced by the
//                          buildHostTools Gradle task
//   openclonkSdl3Sources   SDL3 source tree for the SDLActivity Java classes;
//                          defaults to the download of build_dependencies.sh
//   ndk.dir                NDK location for the buildAndroidDeps task
// ---------------------------------------------------------------------------

val localProps = Properties().apply {
    val file = rootProject.file("local.properties")
    if (file.isFile) file.inputStream().use { load(it) }
}

fun config(key: String): String? =
    providers.gradleProperty(key).orNull
        ?: localProps.getProperty(key)?.takeIf { it.isNotBlank() }

val NDK_VERSION = "26.1.10909125"
val SDL3_VERSION = "3.2.16" // keep in sync with tools/android/build_dependencies.sh

val repoRoot = rootProject.projectDir.parentFile
val hostToolsDir = File(rootProject.projectDir, "build/host-tools")
val defaultSdl3Sources = File(repoRoot, "build/android-deps/src/SDL3-$SDL3_VERSION")

val depsPrefix = config("openclonkDepsPrefix")
val nativeTools = config("openclonkNativeTools")
    ?: File(hostToolsDir, "NativeToolsExport.cmake").absolutePath
val sdl3Sources = config("openclonkSdl3Sources")
    ?: defaultSdl3Sources.absolutePath.takeIf { defaultSdl3Sources.isDirectory }

fun runProcess(vararg args: String, cwd: File = repoRoot, env: Map<String, String> = emptyMap()) {
    val builder = ProcessBuilder(*args).directory(cwd).inheritIO()
    builder.environment().putAll(env)
    val exit = builder.start().waitFor()
    if (exit != 0) throw GradleException("Command failed (exit $exit): ${args.joinToString(" ")}")
}

fun findHostTool(name: String): File =
    hostToolsDir.walkTopDown()
        .firstOrNull { it.isFile && (it.name == name || it.name == "$name.exe") }
        ?: throw GradleException("Host tool '$name' not below $hostToolsDir; run the buildHostTools task first.")

android {
    namespace = "org.openclonk.app"
    compileSdk = 34
    ndkVersion = NDK_VERSION

    defaultConfig {
        applicationId = "org.openclonk.app"
        minSdk = 24
        targetSdk = 34
        versionCode = 1
        versionName = "9.0"

        externalNativeBuild {
            cmake {
                arguments += listOfNotNull(
                    "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
                    // First bring-up without audio; OpenAL Soft for Android
                    // is a later step (see docs/android/README.md).
                    "-DAudio_TK=none",
                    "-DIMPORT_NATIVE_TOOLS=$nativeTools",
                    depsPrefix?.let { "-DOC_ANDROID_DEPS_PREFIX=$it" }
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
    description = "Cross-builds the Android dependencies with the NDK (manual prerequisite, requires bash)."
    doLast {
        val prefix = depsPrefix
            ?: throw GradleException("Set openclonkDepsPrefix in android/local.properties (or -PopenclonkDepsPrefix=...).")
        val ndk = localProps.getProperty("ndk.dir")
            ?: System.getenv("ANDROID_NDK_ROOT")
            ?: localProps.getProperty("sdk.dir")?.let { File(it, "ndk/$NDK_VERSION").absolutePath }
            ?: System.getenv("ANDROID_HOME")?.let { File(it, "ndk/$NDK_VERSION").absolutePath }
            ?: throw GradleException("NDK not found: set ndk.dir in android/local.properties or ANDROID_NDK_ROOT.")
        runProcess(
            "bash", File(repoRoot, "tools/android/build_dependencies.sh").absolutePath,
            env = mapOf("ANDROID_NDK_ROOT" to ndk, "OC_ANDROID_PREFIX" to prefix)
        )
    }
}

val checkOpenClonkConfig by tasks.registering {
    group = "openclonk"
    description = "Validates the OpenClonk Android build configuration with actionable error messages."
    dependsOn(buildHostTools)
    doLast {
        if (depsPrefix == null) {
            throw GradleException(
                "openclonkDepsPrefix is not set. Cross-build the Android dependencies first:\n" +
                "  1. Run the 'buildAndroidDeps' Gradle task (requires bash + NDK), or\n" +
                "  2. run tools/android/build_dependencies.sh manually, then set\n" +
                "     openclonkDepsPrefix in android/local.properties.\n" +
                "  See docs/android/README.md."
            )
        }
        if (!File(depsPrefix).isDirectory) {
            throw GradleException("openclonkDepsPrefix does not exist: $depsPrefix")
        }
        val sdlJava = sdl3Sources?.let { File(it, "android-project/app/src/main/java/org/libsdl/app") }
        if (sdlJava == null || !sdlJava.isDirectory) {
            throw GradleException(
                "SDL3 Java sources not found. Set openclonkSdl3Sources in android/local.properties\n" +
                "to an SDL3 $SDL3_VERSION source tree (the buildAndroidDeps task downloads one to\n" +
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
    doLast {
        val prefix = depsPrefix ?: return@doLast
        listOf("arm64-v8a", "x86_64").forEach { abi ->
            val libDir = File(prefix, "$abi/lib")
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
    doLast {
        val sources = sdl3Sources ?: return@doLast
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
