plugins {
    id("com.android.application")
}

android {
    namespace = "com.vern.game"
    compileSdk = 34
    ndkVersion = "27.2.12479018"

    defaultConfig {
        applicationId = "com.vern.game"
        minSdk = 32
        targetSdk = 34
        versionCode = 14
        versionName = "0.11.1"
        ndk { abiFilters += "arm64-v8a" }  // the only CPU type Quest 3 uses
        externalNativeBuild {
            cmake { arguments += "-DANDROID_STL=c++_static" }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }
    buildFeatures { prefab = true }  // lets CMake find the OpenXR loader

    signingConfigs {
        // A throw-away development key, so updates install over each other no
        // matter which machine built them. NOT for store releases.
        create("dev") {
            storeFile = file("signing/dev.keystore")
            storePassword = "android"
            keyAlias = "androiddebugkey"
            keyPassword = "android"
        }
    }
    buildTypes {
        debug { signingConfig = signingConfigs.getByName("dev") }
        release {
            isMinifyEnabled = false
            signingConfig = signingConfigs.getByName("dev")
        }
    }
    lint { checkReleaseBuilds = false }
}

dependencies {
    implementation("org.khronos.openxr:openxr_loader_for_android:1.1.49")
}
