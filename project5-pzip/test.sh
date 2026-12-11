#!/bin/bash
# Compare pzip/punzip with my-zip/my-unzip from project 2.
# Run: ./test.sh   (compile everything first)

ZIP=../project2-unix-utilities/my-zip
UNZIP=../project2-unix-utilities/my-unzip
mkdir -p tmp

# test inputs: small text, long runs, random data and an empty file
printf "aaaaaaaaaabbbb\n" > tmp/small.txt
head -c 5000000 /dev/zero | tr '\0' 'a' > tmp/runs.txt
head -c 3000000 /dev/urandom | tr -dc 'ab' > tmp/random.txt
: > tmp/empty.txt
seq 1 300000 > tmp/numbers.txt

check() {
    local name=$1; shift
    $ZIP "$@" > tmp/ref.z
    ./pzip "$@" > tmp/out.z
    cat "$@" > tmp/orig
    ./punzip tmp/out.z > tmp/back
    if cmp -s tmp/ref.z tmp/out.z && cmp -s tmp/orig tmp/back; then
        echo "OK    $name"
    else
        echo "FAIL  $name"
    fi
}

check "small file"            tmp/small.txt
check "long run (5 MB 'a')"   tmp/runs.txt
check "random a/b"            tmp/random.txt
check "empty file"            tmp/empty.txt
check "several files"         tmp/small.txt tmp/runs.txt tmp/numbers.txt tmp/empty.txt tmp/random.txt

# several .z files to punzip at once
./pzip tmp/small.txt > tmp/a.z
./pzip tmp/numbers.txt > tmp/b.z
cat tmp/small.txt tmp/numbers.txt > tmp/orig
./punzip tmp/a.z tmp/b.z > tmp/back
if cmp -s tmp/orig tmp/back; then echo "OK    punzip several files"; else echo "FAIL  punzip several files"; fi

rm -rf tmp
