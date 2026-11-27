project('kindlechess', 'cpp', version: '0.8.0', default_options: ['cpp_std=c++17', 'warning_level=2'], meson_version: '>=1.1')

gtk_dep = dependency('gtk+-2.0')

sources = files('src/main.cpp')

# The UCI engine and the piece artwork are compiled into the binary so that a
# single file is enough to run the game. Pass -Dengine=<path to stockfish> to
# embed an engine; without it only the artwork is embedded.
engine_opt = get_option('engine')
engine_inputs = []
engine_arg = ''
if engine_opt != ''
  engine_inputs = files(engine_opt)
  engine_arg = engine_opt
endif

python = find_program('python3')

piece_names = [
  'bb.png', 'bk.png', 'bn.png', 'bp.png', 'bq.png', 'br.png',
  'wb.png', 'wk.png', 'wn.png', 'wp.png', 'wq.png', 'wr.png',
]
piece_paths = []
foreach name : piece_names
  piece_paths += 'Pieces' / name
  piece_paths += 'Pieces' / 'cburnett' / name
  piece_paths += 'Pieces' / 'custom' / name
endforeach

# Only track the artwork that is actually present.
existing_pieces = run_command(
  python,
  '-c',
  'import os, sys\nprint("\\n".join(p for p in sys.argv[1:] if os.path.exists(p)))',
  piece_paths,
  check: false,
)
piece_inputs = []
if existing_pieces.returncode() == 0
  foreach path : existing_pieces.stdout().strip().split('\n')
    if path != ''
      piece_inputs += files(path)
    endif
  endforeach
endif

embedded_assets = custom_target('embedded_assets',
  input: engine_inputs + piece_inputs + files('data/aperturas.json', 'data/lessons.json'),
  output: 'embedded_assets.cpp',
  command: [
    python,
    files('scripts/gen-embedded-assets.py'),
    '@OUTPUT@',
    '--engine', engine_arg,
    '--root', meson.current_source_dir(),
  ],
  build_by_default: true,
)

executable(
  'kindlechess',
  sources + embedded_assets,
  include_directories: include_directories('src'),
  dependencies: [gtk_dep],
  cpp_args: ['-static-libstdc++'],
  link_args: ['-static-libstdc++'],
  install: true
)
