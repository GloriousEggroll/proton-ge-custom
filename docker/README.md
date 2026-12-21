Proton (steamrt4) SDK
=====================

Proton runs inside the [Steam Runtime][srt]. The Proton SDK extends the
[Steam Runtime SDK][srt-sdk] with a custom toolchain and font processing
tools. This directory contains the Dockerfiles for building it locally.
Valve publishes the official images through the [Proton SDK project][sdk].

[srt]: https://gitlab.steamos.cloud/steamrt/steamrt/-/blob/steamrt/steamrt4/README.md
[srt-sdk]: https://gitlab.steamos.cloud/steamrt/steamrt4/sdk
[sdk]: https://gitlab.steamos.cloud/proton/steamrt4/sdk


Local Changes And Testing
-------------------------

Edit the relevant `.Dockerfile.in` file. Run the build command from this
directory and the configure command from a separate build directory.
Set `PROTON_SRC` to the absolute path of your GE-Proton checkout.

Use the same container engine for both steps. For Podman, add `DOCKER=podman`
to the make command and `--container-engine=podman` to the configure command.

### x86_64

```sh
make proton
```

The build produces a versioned development tag and a local `latest` tag.
To select the latter, run

```sh
"$PROTON_SRC/configure.sh" --proton-sdk-image=registry.gitlab.steamos.cloud/proton/steamrt4/sdk/x86_64:latest
```


ARM64 Containers
----------------

The SDK makefile calls this architecture `aarch64`. The Proton configure
script uses `arm64` and defaults to `x86_64` even with a custom image.

```sh
make BUILD_ARCH=aarch64 proton-llvm
```

```sh
"$PROTON_SRC/configure.sh" --target-arch=arm64 --proton-sdk-image=registry.gitlab.steamos.cloud/proton/steamrt4/sdk/arm64-llvm:latest
```


Official Images
---------------

To update the official Proton SDK images:

1) Update the image build rules and the base `STEAMRT_VERSION` numbers in files
   in this directory, test locally, commit and push the changes.

2) Update `.gitlab-ci.yml` in the
   [Proton SDK](https://gitlab.steamos.cloud/proton/steamrt4/sdk)
   repository to point to the new commit, commit and push to trigger a
   new build of `-dev` images.

3) Once the images are satisfying, tag the version in Proton SDK
   repository and push the tag, this will trigger a new build of the
   images and version them with the same tag as the Git tag.

4) Once the images have been published, update the default `STEAMRT_IMAGE`
   version number in the top-level `Makefile.in` to use the newly built images
   by default.

Any change or addition to GPL-ed source first requires to update or add
the corresponding source to <https://repo.steampowered.com/proton-sdk>.
The `SOURCES_URLBASE` variable must be used to download the sources
from there, and its SHA256 must be added to validate the sources in the
same way the existing code does.


Technical Details
-----------------

The images are built incrementally, with intermediate images created
for each component of the toolchain, then assembled together in a single
`proton` image.

The reason behind this is to optimize the use of docker cache, so that
components that didn't change do not require to be rebuilt every time,
saving a lot of time in the build process, when only small additions are
made.

It also lets us build several components of the toolchain separately,
in parallel. This is especially the case when building the images on
the <https://gitlab.steamos.cloud> CI.

Because the `ARG` parameter in Dockerfile doesn't behave nicely with
docker caches it is avoided, and `Dockerfile.in` are used with variable
replacements done using `sed`.

The <https://gitlab.steamos.cloud> CI uses Kaniko instead of Docker,
with a bit of script conversion to generate commands usable there. More
details are available in
[Proton SDK](https://gitlab.steamos.cloud/proton/steamrt4/sdk).
