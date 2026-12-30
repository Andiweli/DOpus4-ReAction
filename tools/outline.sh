#!/bin/sh
# outline.sh FILE... : function definitions (line numbers) of C files - a quick map before reading
for f in "$@"; do
  echo "== $f ($(wc -l < "$f") lines)"
  awk '/^[A-Za-z_][A-Za-z0-9_ \*]*[ \*]?[A-Za-z_][A-Za-z0-9_]*[ ]*\(/ && !/;[ ]*$/ && !/^(extern|typedef|#)/ {print NR": "$0}' "$f"
done
