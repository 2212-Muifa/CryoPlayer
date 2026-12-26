#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
source_dir="${root}/work/ffmpeg-src"
build_dir="${root}/work/ffmpeg-build-min"
prefix_dir="${root}/work/ffmpeg-min"

mkdir -p "${build_dir}" "${prefix_dir}"
cd "${build_dir}"

"${source_dir}/configure" \
  --prefix="${prefix_dir}" \
  --enable-shared \
  --disable-static \
  --disable-programs \
  --disable-doc \
  --disable-debug \
  --disable-x86asm \
  --disable-autodetect \
  --disable-network \
  --disable-avdevice \
  --disable-avfilter \
  --disable-swscale \
  --disable-everything \
  --enable-avcodec \
  --enable-avformat \
  --enable-avutil \
  --enable-swresample \
  --enable-protocol=file \
  --enable-demuxer=aac,ac3,aiff,ape,asf,caf,dsf,flac,loas,matroska,mov,mp3,ogg,tak,w64,wav,wv \
  --enable-decoder=aac,aac_fixed,aac_latm,ac3,ac3_fixed,adpcm_ima_wav,adpcm_ms,adpcm_yamaha,alac,als,ape,dca,dsd_lsbf,dsd_lsbf_planar,dsd_msbf,dsd_msbf_planar,eac3,flac,mlp,mp1,mp2,mp3,mp3float,opus,pcm_alaw,pcm_f32be,pcm_f32le,pcm_f64be,pcm_f64le,pcm_mulaw,pcm_s16be,pcm_s16le,pcm_s24be,pcm_s24le,pcm_s32be,pcm_s32le,pcm_s8,pcm_u16be,pcm_u16le,pcm_u24be,pcm_u24le,pcm_u32be,pcm_u32le,pcm_u8,tak,truehd,vorbis,wavpack,wmalossless,wmapro,wmav1,wmav2,wmavoice \
  --enable-parser=aac,aac_latm,ac3,dca,flac,mpegaudio,opus,vorbis

make -j"$(nproc)"
make install
