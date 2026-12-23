#!/bin/sh
# Copia le sorgenti di upstream/nolf/src in native/src (ignorata da git: il
# motore ricostruito non ha una licenza dichiarata) e vi applica le modifiche
# del port. native/src ha un repository git locale proprio, così ogni modifica
# resta confrontabile con l'originale (git -C native/src diff import).
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
[ ! -e "$here/src" ] || { echo "$here/src esiste già: spostala prima di reimportare" >&2; exit 1; }
mkdir "$here/src"
cd "$here/../upstream/nolf"
find src \( -path src/engine/d3d -o -path src/engine/launcher -o -path src/engine/nolfserv -o -path src/lithshared/xbox_msvc \) -prune -o -type f \
  \( -iname '*.h' -o -iname '*.cpp' -o -iname '*.c' -o -iname '*.inl' -o -iname '*.y' -o -iname '*.l' -o -iname '*.dsp' -o -iname '*.rsp' -o -iname vtables.txt -o -iname '*.rc' -o -iname '*.txt' \) -print \
  | sort -u | while IFS= read -r f; do mkdir -p "$here/$(dirname "$f")"; cp "$f" "$here/$f"; done
# Trasformazioni meccaniche: fine riga, separatori degli #include e ## che non
# formano un token valido.
cd "$here/src"
find . -type f \( -iname '*.h' -o -iname '*.cpp' -o -iname '*.c' -o -iname '*.inl' -o -iname '*.y' -o -iname '*.l' \) -print0 | LC_ALL=C xargs -0 perl -i -pe \
  's/\r$//; if (/^\s*#\s*include/) { s{\\}{/}g }'
# flex e bison come nel progetto originale (prefisso yyanimation)
( cd game/ObjectDLL; [ ! -f AnimationLex.l ] || { flex -Pyyanimation -oAnimationLex.cpp AnimationLex.l
  bison -d -pyyanimation -o AnimationParse.cpp AnimationParse.y; mv -f AnimationParse.hpp AnimationLexSymbols.h 2>/dev/null || mv -f AnimationParse.cpp.h AnimationLexSymbols.h; } )
git init -q .; git config core.autocrlf false; git add -A; git -c user.name=port -c user.email=port@localhost commit -qm "import nolfsrc f5bdcc13"; git tag import
[ ! -s "$here/patches/port.patch" ] || git apply "$here/patches/port.patch"
