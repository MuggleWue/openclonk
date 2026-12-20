plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

// Locations of the prebuilt native dependencies and the host tools export.
// Both are required; see docs/android/README.md for how to produce them.
//   ./gradlew -PopenclonkDepsPrefix=/path/to/prefix \
//             -PopenclonkNativeTools=/path/to/host/NativeToolsExport.cmake \
//             -PopenclonkSdl3Sources=/path/to/SDL3-source \
//             assembleDebug
val depsPrefix = providers.gradleProperty("openclonkDepsPrefix")
val nativeTools = providers.gradleProperty("openclonkNativeTools")
val sdl3Sources = providers.gradleProperty("openclonkSdl3Sources")

android {
    namespace = "org.openclonk.app"
    compileSdk = 34
    ndkVersion = "26.1.10909125"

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
                    depsPrefix.orNull?.let { "-DOC_ANDROID_DEPS_PREFIX=$it" },
                    nativeTools.orNull?.let { "-DIMPORT_NATIVE_TOOLS=$it" }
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

// Copy the prebuilt dependency shared libraries (<prefix>/<abi>/lib/*.so)
// into the APK.
val syncNativeLibs by tasks.registering {
    description = "Copies prebuilt Android dependency shared libraries into jniLibs"
    doLast {
        val prefix = depsPrefix.orNull?.asFile ?: return@doLast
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
    description = "Copies SDL3 Android Java sources into the app"
    doLast {
        val sources = sdl3Sources.orNull?.asFile ?: return@doLast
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
    dependsOn(syncNativeLibs, syncSdlJava)
}
