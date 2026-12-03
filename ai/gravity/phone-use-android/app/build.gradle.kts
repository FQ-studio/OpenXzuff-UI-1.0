plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}
android {
    namespace = "studio.fq.gravity.phoneuse"
    compileSdk = 35
    defaultConfig {
        applicationId = "studio.fq.gravity.phoneuse"
        minSdk = 26
        targetSdk = 35
        versionCode = 1
        versionName = "0.1.0"
    }
}
