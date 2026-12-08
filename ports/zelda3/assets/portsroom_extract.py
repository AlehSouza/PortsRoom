# PortsRoom: one-shot asset builder used by the Windows .exe on its first launch.
#
#   portsroom_extract.py <rom path> <output zelda3_assets.dat> [error file]
#
# Frozen with PyInstaller into a single extractor that is embedded in the public .exe.
# It contains only code (and the repo's own helper images), never game data: the data is
# read from the player's own ROM at runtime and written next to the game.
import argparse
import os
import shutil
import sys
import traceback


def base_dir():
  frozen = getattr(sys, '_MEIPASS', None)
  if frozen:
    return frozen
  return os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def run(rom, out):
  base = base_dir()
  assets = os.path.join(base, 'assets')
  os.chdir(assets)
  if assets not in sys.path:
    sys.path.insert(0, assets)

  print('Lendo a ROM: %s' % rom, flush=True)
  import util
  util.load_rom(rom)

  print('Extraindo os dados do jogo da ROM (isso leva cerca de 1 minuto)...', flush=True)
  import extract_resources
  extract_resources.main()

  print('Montando zelda3_assets.dat...', flush=True)
  import compile_resources
  compile_resources.main(argparse.Namespace(sprites_from_png=False, languages=None,
                                            print_assets_header=False, extract_from_rom=True))

  tmp = out + '.tmp'
  shutil.copyfile(os.path.join(base, 'zelda3_assets.dat'), tmp)
  os.replace(tmp, out)
  print('Pronto: %s' % out, flush=True)


def main():
  if len(sys.argv) < 3:
    print('uso: portsroom_extract <rom> <saida.dat> [arquivo_de_erro]')
    return 2
  rom, out = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
  err = os.path.abspath(sys.argv[3]) if len(sys.argv) > 3 else None
  try:
    run(rom, out)
    return 0
  except Exception as e:
    traceback.print_exc()
    if err:
      msg = str(e).strip() or traceback.format_exc()
      with open(err, 'w', encoding='utf-8') as f:
        f.write(msg)
    return 1


if __name__ == '__main__':
  sys.exit(main())
