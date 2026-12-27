# WebP image decoder for Symbian

An image decoder plugin that lets the built-in browser of the Nokia 808 PureView (Symbian Belle FP2)
show WebP images. The browser decodes all its images through the Image Conversion Library (ICL) of
Symbian, so it needs no change itself, and other programs that use `CImageDecoder` can open WebP
files as well.

- Lossy and lossless images, with transparency
- Animations
- ARMv6 SIMD code for the ARM11 processor

## Install

Get `webpcodec.sis` from the releases. It is **not signed**, and the plugin has all capabilities
except `TCB`, because it is loaded into the processes of the browser. The phone therefore needs a
patched installer (InstallServer) that accepts such packages.

Close the browser completely, or restart the phone, after the installation.

## Limits

- Animations play once. The browser reads the loop count only from GIF files.
- Transparent animations have hard edges, because the browser cannot clear the previous frame with an
  8-bit mask.
- The browser does not show frames for less than 51 ms, so the plugin merges shorter ones.
- The browser keeps every frame in memory. Of an animation that needs more than 24 MB, only the first
  frame is shown.
- The browser does not open the address of a `.webp` file directly, only images in a page.

The package installs on S60 5th Edition and later, but only the Nokia 808 has been tried.

## Build

The plugin builds with the S60 5th Edition SDK and its GCCE compiler:

    cd group
    bldmake bldfiles
    abld build gcce urel

`sis/webpcodec.pkg` expects the SDK in `C:\S60\devices\S60_5th_Edition_SDK_v1.0`; `makesis` turns it
into the package. The scripts in `tools` do all of this from another computer, through a Windows XP
virtual machine on a build host. They are specific to that setup.

`group/webptest.mmp` is a test that compares the ARMv6 functions with the C ones, bit by bit, and
times both.

## libwebp

`libwebp` holds the decoder of [libwebp](https://chromium.googlesource.com/webm/libwebp) 1.6.0. The
changes are the new file `src/dsp/armv6.c` and the calls that enable it in `dec.c`, `lossless.c` and
`upsampling.c`.

## License

[MIT](LICENSE), except for the `libwebp` directory, which stays under the
[license of libwebp](libwebp/COPYING) with its [patent grant](libwebp/PATENTS).
