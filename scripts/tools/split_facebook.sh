#!/bin/bash

cd data/facebook

CSV_FILE="facebook.csv"
SPLITCNT=20
PREFIX="facebook_split_"

# Get header and total lines
header=$(head -1 "$CSV_FILE")
total_lines=$(($(wc -l < "$CSV_FILE") - 1))  # Exclude header
lines_per_file=$((total_lines / SPLITCNT))

# Split the data (starting from 00)
tail -n +2 "$CSV_FILE" | split -d -a 2 -l $lines_per_file - temp_split_
temp_split_count=$(ls temp_split_* 2>/dev/null | wc -l)

# Handle the files (0 to SPLITCNT-1 as well as SPLITCNT if any)
for i in $(seq 0 $((temp_split_count - 1))); do
    echo "$header" > "${PREFIX}${i}.csv"

    part_file="temp_split_$(printf "%02d" $i)"
    
    if [ -f "$part_file" ]; then
        cat "$part_file" >> "${PREFIX}${i}.csv"
        rm "$part_file"
    fi
done
