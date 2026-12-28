plugins {
    id("com.android.application")
}

android {
    namespace = "com.mixpilot.remote"
    compileSdk = 36

    defaultConfig {
        applicationId = "com.mixpilot.remote"
        minSdk = 26
        targetSdk = 34
        versionCode = 3
        versionName = "0.3.0-dev"
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
