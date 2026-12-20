#!/bin/sh
file_name=$1
reps=$2

if [ ! -f "$file_name" ]; then
  echo "File ${file_name} doesn't exist"
  exit
fi

if ((reps <= 0 || reps > 255)); then
  echo "Repetition number must be between 1 and 255"
  exit
fi

# Strip the file extension
file="${file_name%.*}"

mkdir $file
mkdir $file'/pbms'

# Adaptation conversions (forcing the target resolution, applying bw filter and extracting frames)
echo "Converting to 128x64 b&w"
ffmpeg -i $file'.gif' -vf "scale=128:64:force_original_aspect_ratio=decrease,pad=128:64:-1:-1:color=white" $file'_boxed.gif' >/dev/null 2>&1
ffmpeg -i $file'_boxed.gif' -f lavfi -i color=gray:s=128x64 -f lavfi -i color=black:s=128x64 -f lavfi -i color=white:s=128x64 -filter_complex threshold $file'_boxed_bw.gif' >/dev/null 2>&1
echo "Extracting frames"
ffmpeg -i $file'_boxed_bw.gif' "$file/pbms/%4d.pbm" >/dev/null 2>&1

# Move intermediary files to the project folder
echo "Creating file tree"
mv $file'.gif' "$file/$file.gif"
mv $file'_boxed_bw.gif' "$file/${file}_boxed_bw.gif"
mv $file'_boxed.gif' "$file/${file}_boxed.gif"

# Obtain fps
echo "Writting pix file header"
fps=$(ffprobe -v error -select_streams v -of default=noprint_wrappers=1:nokey=1 -show_entries stream=r_frame_rate "$file/$file.gif"|awk -F/ '{ if ($2) print int($1 / $2); else print $1 }')
echo "Detected fps: ${fps}"
# Convert fps and repetition amount into hex
xfps=$(printf '%x\n' $fps)
xreps=$(printf '%x\n' $reps)
# Dump fps and reps metadata to final file
printf "\x${xfps}" >> "${file}/${file}.pix"
printf "\x${xreps}" >> "${file}/${file}.pix"
# Pad the file to a full frame (first frame is the file's header)
dd if=/dev/zero of="${file}/${file}.pix" bs=1 count=1022 seek=2 >/dev/null 2>&1

# Concat all frames and append to the final file
echo "Writting frames to the pix file"
for i in $(ls $file'/pbms'); do
    #echo "${file}/pbms/${i}"
    dd bs=1 skip=10 if="${file}/pbms/${i}" of="${file}/pbms/${i}.final" >/dev/null 2>&1
    cat "${file}/pbms/${i}.final" >> "${file}/${file}.pix"
    rm "${file}/pbms/${i}.final"
done
echo "OK"
echo "Saved as ${file}/${file}.pix"

