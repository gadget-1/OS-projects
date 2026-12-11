/*
 * pzip - parallel run-length encoding with pthreads
 *
 * Output format is the same as my-zip in project 2: for every run a
 * 4-byte int (run length) and then the character.
 *
 * Idea:
 *  - all input files are mmap()ed and cut into chunks of CHUNK_SIZE bytes
 *  - worker threads take the next free chunk from a shared counter and
 *    compress it into their own output buffer (no locking needed for that)
 *  - the main thread writes the results in the original chunk order and
 *    joins the last run of a chunk with the first run of the next one if
 *    they have the same character
 *
 * Because the threads pick chunks one by one, a fast thread just takes
 * more chunks and a slow thread does not keep the others waiting.
 *
 * Sources:
 *  - OSTEP chapters 26-30 (threads, locks, condition variables)
 *  - man pages mmap(2), get_nprocs(3), pthread_cond_wait(3p)
 */
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysinfo.h>
#include <unistd.h>

#define CHUNK_SIZE (1024 * 1024)   /* 1 MiB per task */
#define ENTRY_SIZE 5               /* 4-byte int + char */

typedef struct {
    int count;
    char c;
} Run;

typedef struct {
    const char *data;   /* start of the chunk inside a mapped file */
    size_t len;
    /* result, filled by a worker. The middle runs are already in the
     * 5-byte file format in 'out', only the first and the last run are
     * kept separately because they may have to be joined with the
     * neighbour chunks */
    Run first, last;
    char *out;
    size_t outlen;
    size_t nruns;
    int done;           /* set to 1 when runs is ready */
} Task;

static Task *tasks;
static size_t ntasks;
static size_t next_task = 0;        /* next chunk a worker should take */

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t task_done = PTHREAD_COND_INITIALIZER;

static void die(const char *msg) {
    printf("%s\n", msg);
    exit(1);
}

static void *xmalloc(size_t size) {
    void *p = malloc(size);
    if (p == NULL)
        die("pzip: malloc failed");
    return p;
}

/* RLE for one chunk. Worst case every byte is its own run (5 bytes out) */
static void compress_chunk(Task *t) {
    char *out = xmalloc(t->len * ENTRY_SIZE);
    size_t pos = 0;
    size_t n = 0;
    Run prev = {0, 0};
    const char *p = t->data;
    const char *end = t->data + t->len;

    while (p < end) {
        char c = *p;
        const char *start = p;
        while (p < end && *p == c)
            p++;
        Run run = { (int)(p - start), c };  /* <= CHUNK_SIZE, fits in int */

        if (n == 0) {
            t->first = run;
        } else if (n >= 2) {
            /* 'prev' is not the first run, so it is a middle run */
            memcpy(out + pos, &prev.count, sizeof(int));
            out[pos + sizeof(int)] = prev.c;
            pos += ENTRY_SIZE;
        }
        prev = run;
        n++;
    }
    t->last = prev;   /* same as first if there is only one run */
    t->out = out;
    t->outlen = pos;
    t->nruns = n;
}

static void *worker(void *arg) {
    (void)arg;
    for (;;) {
        pthread_mutex_lock(&lock);
        size_t i = next_task++;
        pthread_mutex_unlock(&lock);
        if (i >= ntasks)
            break;

        compress_chunk(&tasks[i]);

        pthread_mutex_lock(&lock);
        tasks[i].done = 1;
        pthread_cond_broadcast(&task_done);
        pthread_mutex_unlock(&lock);
    }
    return NULL;
}

static void write_run(Run r) {
    fwrite(&r.count, sizeof(int), 1, stdout);
    fwrite(&r.c, 1, 1, stdout);
}

int main(int argc, char *argv[]) {
    if (argc < 2)
        die("pzip: file1 [file2 ...]");

    int nfiles = argc - 1;
    char **maps = xmalloc(nfiles * sizeof(char *));
    size_t *sizes = xmalloc(nfiles * sizeof(size_t));

    /* 1. map every file and count how many chunks we get */
    ntasks = 0;
    for (int f = 0; f < nfiles; f++) {
        int fd = open(argv[f + 1], O_RDONLY);
        if (fd < 0)
            die("pzip: cannot open file");
        struct stat st;
        if (fstat(fd, &st) != 0)
            die("pzip: cannot open file");

        sizes[f] = (size_t)st.st_size;
        maps[f] = NULL;
        if (sizes[f] > 0) {   /* mmap with length 0 is an error */
            maps[f] = mmap(NULL, sizes[f], PROT_READ, MAP_PRIVATE, fd, 0);
            if (maps[f] == MAP_FAILED)
                die("pzip: cannot open file");
        }
        close(fd);   /* the mapping stays valid after close */
        ntasks += (sizes[f] + CHUNK_SIZE - 1) / CHUNK_SIZE;
    }

    /* 2. make the task list, chunks are in the same order as the input */
    tasks = xmalloc((ntasks > 0 ? ntasks : 1) * sizeof(Task));
    size_t t = 0;
    for (int f = 0; f < nfiles; f++) {
        for (size_t off = 0; off < sizes[f]; off += CHUNK_SIZE) {
            size_t left = sizes[f] - off;
            tasks[t].data = maps[f] + off;
            tasks[t].len = left < CHUNK_SIZE ? left : CHUNK_SIZE;
            tasks[t].out = NULL;
            tasks[t].outlen = 0;
            tasks[t].nruns = 0;
            tasks[t].done = 0;
            t++;
        }
    }

    /* 3. one thread per CPU, but not more threads than tasks */
    size_t nthreads = (size_t)get_nprocs();
    if (nthreads > ntasks)
        nthreads = ntasks;
    pthread_t *threads = xmalloc((nthreads > 0 ? nthreads : 1) * sizeof(pthread_t));
    for (size_t i = 0; i < nthreads; i++) {
        if (pthread_create(&threads[i], NULL, worker, NULL) != 0)
            die("pzip: cannot create thread");
    }

    /* 4. main thread writes the chunks in order while the workers are
     *    still compressing the later ones */
    Run cur = {0, 0};   /* run that may still continue in the next chunk */
    for (size_t i = 0; i < ntasks; i++) {
        pthread_mutex_lock(&lock);
        while (!tasks[i].done)
            pthread_cond_wait(&task_done, &lock);
        pthread_mutex_unlock(&lock);

        Task *tk = &tasks[i];
        Run first = tk->first;
        /* same char continues over the chunk border -> one run.
         * If the sum would not fit into an int, start a new run */
        if (cur.count > 0 && first.c == cur.c &&
            first.count <= INT_MAX - cur.count) {
            cur.count += first.count;
        } else {
            if (cur.count > 0)
                write_run(cur);
            cur = first;
        }

        if (tk->nruns >= 2) {
            /* the second run has another char, so 'cur' is complete */
            write_run(cur);
            if (fwrite(tk->out, 1, tk->outlen, stdout) != tk->outlen)
                die("pzip: write failed");
            cur = tk->last;
        }
        free(tk->out);
    }
    if (cur.count > 0)
        write_run(cur);

    for (size_t i = 0; i < nthreads; i++)
        pthread_join(threads[i], NULL);

    for (int f = 0; f < nfiles; f++) {
        if (maps[f] != NULL)
            munmap(maps[f], sizes[f]);
    }
    free(threads);
    free(tasks);
    free(maps);
    free(sizes);

    if (fflush(stdout) != 0)
        die("pzip: write failed");
    return 0;
}
