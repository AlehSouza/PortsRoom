# Source list of the embedded snes9x libretro core (sourced by build scripts).
S9X="$COMMON/third_party/snes9x"
LRC=$S9X/libretro/libretro-common
CORE_C="$S9X/c4emu.c $S9X/msu1.c $S9X/zipfile.c $S9X/srtc.c $S9X/obc1.c $S9X/bsflash.c $S9X/tile.c
  $S9X/bsx.c $S9X/spc7110.c $S9X/fxemu.c $S9X/sdd1.c $S9X/seta.c $S9X/sa1hw.c $S9X/dsp.c
  $S9X/filter/snes_ntsc.c
  $LRC/compat/compat_posix_string.c $LRC/compat/compat_strcasestr.c $LRC/compat/compat_snprintf.c
  $LRC/compat/compat_strl.c $LRC/compat/fopen_utf8.c $LRC/encodings/encoding_utf.c
  $LRC/encodings/encoding_crc32.c $LRC/encodings/encoding_deflate.c $LRC/features/features_cpu.c
  $LRC/file/file_path.c $LRC/file/file_path_io.c $LRC/streams/file_stream.c
  $LRC/streams/file_stream_transforms.c $LRC/string/rstrtod.c $LRC/string/stdstring.c
  $LRC/time/rtime.c $LRC/vfs/vfs_implementation.c $LRC/vfs/vfs_hybrid.c $LRC/file/retro_dirent.c"
CORE_CXX="$S9X/apu/apu.cpp $S9X/apu/bapu/dsp/sdsp.cpp $S9X/apu/bapu/smp/smp.cpp
  $S9X/apu/bapu/smp/smp_state.cpp $S9X/cheats2.cpp $S9X/clip.cpp $S9X/controls.cpp $S9X/cpu.cpp
  $S9X/cpuexec.cpp $S9X/cpuops.cpp $S9X/crosshairs.cpp $S9X/dma.cpp $S9X/gfx.cpp $S9X/globals.cpp
  $S9X/loadzip.cpp $S9X/memmap.cpp $S9X/ppu.cpp $S9X/sa1.cpp $S9X/sa1cpu.cpp $S9X/snapshot.cpp
  $S9X/sha256.cpp $S9X/bml.cpp $S9X/fscompat.cpp $S9X/libretro/libretro.cpp"
CORE_FLAGS="-O2 -DNDEBUG -D__LIBRETRO__ -DSKIP_STDIO_REDEFINES -DHAVE_STRINGS_H -DRIGHTSHIFT_IS_SAR
  -I$S9X/libretro -I$LRC/include -I$S9X -I$S9X/apu -I$S9X/apu/bapu -w"
