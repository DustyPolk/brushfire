#!/bin/sh
# Section 3 of the specification: which folder may use which. Fails and names the lines that break a border.
cd "$1" || exit 1
bad=0
# FOLDER, then the only things in quotes or angle brackets that it must not include.
check() {
    folder=$1; shift
    found=$(grep -rnE "#include +[<\"]($1)" "$folder" 2>/dev/null)
    if [ -n "$found" ]; then echo "$folder may not use:"; echo "$found"; bad=1; fi
}
check paint 'look/|files/|app/|drive/|SDL|plutovg|zstd|png|webp|stb|qoi|chrono|ctime|time\.h|fstream|cstdio|iostream|filesystem|unistd'
check look  'paint/|files/|app/|drive/|SDL|zstd|png|webp|stb|qoi'
check files 'look/|app/|drive/|SDL|plutovg'
check app   'drive/'
# The state of the app, its panels and their pictures know no SDL.
for f in app/app app/hand app/library app/library_panel app/report app/keys app/panels app/places app/features app/faces app/previews \
         app/line app/links app/pad app/studio app/studio_face app/values; do
    for e in hpp cpp; do
        if [ -f $f.$e ] && grep -nE '#include +[<"]SDL' $f.$e; then echo "$f.$e may not use SDL"; bad=1; fi
    done
done
exit $bad
