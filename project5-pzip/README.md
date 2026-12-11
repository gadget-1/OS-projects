Project 5: Parallel zip

Parallel version of my-zip / my-unzip from project 2, made with pthreads. The file format is the same (4-byte int + char), so pzip output can be opened with my-unzip and my-zip output with punzip.

    gcc -o pzip pzip.c -Wall -Werror -pthread
    gcc -o punzip punzip.c -Wall -Werror -pthread

Usage:

    ./pzip file1 [file2 ...] > out.z
    ./punzip out1.z [out2.z ...]

How pzip works:
 1. All input files are opened with mmap(), so the threads can read them straight from memory.
 2. The files are cut into 1 MiB chunks. Chunks are in the same order as the input.
 3. Number of threads = get_nprocs() (but not more than there are chunks).
 4. Each worker takes the next free chunk from a shared counter (protected with a mutex) and compresses it into its own array. A fast thread just takes more chunks, so a slow thread does not slow down the others too much.
 5. The main thread waits for the chunks in order (condition variable), writes them and joins the runs over the chunk and file borders, so the output is exactly the same as from my-zip.

punzip works the same way: the compressed files are cut into tasks of 65536 entries, the workers expand them into buffers and the main thread writes the buffers in order.

Errors: no files -> usage message and exit 1, file cannot be opened -> "pzip: cannot open file" / "punzip: cannot open file" and exit 1, malloc fails -> "... malloc failed" and exit 1.

test.sh compares pzip against my-zip with a few test files (needs ../project2-unix-utilities to be compiled first).

Sources: OSTEP chapters 26-30 (threads, locks, condition variables), https://github.com/remzi-arpacidusseau/ostep-projects/tree/master/concurrency-pzip, man pages mmap(2), get_nprocs(3)
