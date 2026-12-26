# Third-party components

The portable bundle uses a custom FFmpeg 9.1 shared-library build and the MSYS2 UCRT64 threading runtime.

- FFmpeg was compiled without `--enable-gpl`, `--enable-nonfree` or `--enable-version3`. Its configure output identifies the resulting libraries as LGPL version 2.1 or later.
- Only file I/O, audio demuxers, audio decoders and `libswresample` are enabled. Video decoders, encoders, filters, device access and networking are disabled.
- The LGPL 2.1 text is included as `licenses/COPYING.LGPLv2.1`.
- The libraries are loaded dynamically as separate DLLs. Before public distribution, provide the corresponding source and build information as required by the LGPL, and review patent licensing for codecs such as AAC and MP3.
- This notice is not legal advice and is not a substitute for the complete license notices shipped with a public release.
