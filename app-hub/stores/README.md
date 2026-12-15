# OpenXzuff UI Store Registry

`store-registry.json` is the platform's store-provider registry.

## Store order

1. **Xzuff App Hub** — primary native catalog. Packages are expected to be installed through the Gravity package manager and verified against OpenXzuff UI trust policy.
2. **Aurora Store** — secondary, external Android store client (`com.aurora.store`). Its upstream project is https://gitlab.com/AuroraOSS/AuroraStore.

## Aurora Store integration boundary

Aurora Store is registered as an external Android application, not copied into this repository and not reimplemented as a package source. OpenXzuff UI must obtain and distribute its APK from the upstream project under that project's licensing and release terms.

The registry entry is **not** proof that Aurora Store already launches on Gravity Kernel. Actual availability depends on a working Android application runtime, APK package installer, Android-compatible framework services, networking, and the access method supported by Aurora Store. ART Minimal is still under development, so this integration is registered but not runtime-verified.

Before installation, the platform must verify the APK signer and package identity, show the external-store trust warning, and require an explicit user action. Do not silently enable unknown-source installation globally.

## Runtime integration sequence

1. The system store manager reads this registry and displays the primary and secondary providers.
2. Selecting Aurora Store checks whether `com.aurora.store` is installed.
3. If absent, the user is directed to the official upstream release source; the OS must not fetch APKs from unofficial mirrors.
4. The package installer verifies signer, package ID, manifest, and requested permissions.
5. The app is launched through ART only after package installation succeeds.
6. If ART or required Android framework services are unavailable, the store manager reports the provider as unsupported rather than pretending it is ready.
