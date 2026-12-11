/*
 * punzip - parallel unzip for files made by pzip / my-zip
 *
 * Every compressed file is a list of 5-byte entries (4-byte int + char).
 * The files are mmap()ed and cut into tasks of ENTRIES_PER_TASK entries.
 * Worker threads take tasks from a shared counter, expand them into
 * their own buffer, and the main thread writes the buffers to stdout in
 * the right order (same structure as in pzip.c).
 *
 * Several files can be given, the output is one stream like in my-unzip.
 * Unlike in zipping, nothing has to be joined between tasks, because an
 * entry is never split into two tasks.
 *
 * Sources: OSTEP chapters 26-30, man pages mmap(2), get_nprocs(3)
 */
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysinfo.h>
#include <unistd.h>

#define ENTRY_SIZE 5
#define ENTRIES_PER_TASK (64 * 1024)

typedef struct {
    const char *data;   /* first entry of this task */
    size_t nentries;
    char *out;          /* expanded text, filled by a worker */
    size_t outlen;
    int done;
} Task;

static Task *tasks;
static size_t ntasks;
static size_t next_task = 0;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t task_done = PTHREAD_COND_INITIALIZER;

static void die(const char *msg) {
    printf("%s\n", msg);
    exit(1);
}

static void *xmalloc(size_t size) {
    void *p = malloc(size);
    if (p == NULL)
        die("punzip: malloc failed");
    return p;
}

/* read the count of entry k. memcpy because the int is not aligned */
static int entry_count(const char *data, size_t k) {
    int count;
    memcpy(&count, data + k * ENTRY_SIZE, sizeof(int));
    return count;
}

static void expand_task(Task *t) {
    /* first pass: how much output this task makes */
    size_t total = 0;
    for (size_t k = 0; k < t->nentries; k++) {
        int count = entry_count(t->data, k);
        if (count > 0)
            total += (size_t)count;
    }

    /* second pass: write the characters */
    char *out = xmalloc(total > 0 ? total : 1);
    size_t pos = 0;
    for (size_t k = 0; k < t->nentries; k++) {
        int count = entry_count(t->data, k);
        char c = t->data[k * ENTRY_SIZE + sizeof(int)];
        if (count > 0) {
            memset(out + pos, c, (size_t)count);
            pos += (size_t)count;
        }
    }
    t->out = out;
    t->outlen = total;
}

static void *worker(void *arg) {
    (void)arg;
    for (;;) {
        pthread_mutex_lock(&lock);
        size_t i = next_task++;
        pthread_mutex_unlock(&lock);
        if (i >= ntasks)
            break;

        expand_task(&tasks[i]);

        pthread_mutex_lock(&lock);
        tasks[i].done = 1;
        pthread_cond_broadcast(&task_done);
        pthread_mutex_unlock(&lock);
    }
    return NULL;
}

int main(int argc, char *argv[]) {
    if (argc < 2)
        die("punzip: file1 [file2 ...]");

    int nfiles = argc - 1;
    char **maps = xmalloc(nfiles * sizeof(char *));
    size_t *sizes = xmalloc(nfiles * sizeof(size_t));
    size_t *nentries = xmalloc(nfiles * sizeof(size_t));

    ntasks = 0;
    for (int f = 0; f < nfiles; f++) {
        int fd = open(argv[f + 1], O_RDONLY);
        if (fd < 0)
            die("punzip: cannot open file");
        struct stat st;
        if (fstat(fd, &st) != 0)
            die("punzip: cannot open file");

        sizes[f] = (size_t)st.st_size;
        /* a broken last entry (less than 5 bytes) is ignored, the same
         * way as my-unzip stops when fread cannot read a whole entry */
        nentries[f] = sizes[f] / ENTRY_SIZE;
        maps[f] = NULL;
        if (sizes[f] > 0) {
            maps[f] = mmap(NULL, sizes[f], PROT_READ, MAP_PRIVATE, fd, 0);
            if (maps[f] == MAP_FAILED)
                die("punzip: cannot open file");
        }
        close(fd);
        ntasks += (nentries[f] + ENTRIES_PER_TASK - 1) / ENTRIES_PER_TASK;
    }

    tasks = xmalloc((ntasks > 0 ? ntasks : 1) * sizeof(Task));
    size_t t = 0;
    for (int f = 0; f < nfiles; f++) {
        for (size_t e = 0; e < nentries[f]; e += ENTRIES_PER_TASK) {
            size_t left = nentries[f] - e;
            tasks[t].data = maps[f] + e * ENTRY_SIZE;
            tasks[t].nentries = left < ENTRIES_PER_TASK ? left : ENTRIES_PER_TASK;
            tasks[t].out = NULL;
            tasks[t].outlen = 0;
            tasks[t].done = 0;
            t++;
        }
    }

    size_t nthreads = (size_t)get_nprocs();
    if (nthreads > ntasks)
        nthreads = ntasks;
    pthread_t *threads = xmalloc((nthreads > 0 ? nthreads : 1) * sizeof(pthread_t));
    for (size_t i = 0; i < nthreads; i++) {
        if (pthread_create(&threads[i], NULL, worker, NULL) != 0)
            die("punzip: cannot create thread");
    }

    /* write the results in order and free each buffer right after it
     * is written */
    for (size_t i = 0; i < ntasks; i++) {
        pthread_mutex_lock(&lock);
        while (!tasks[i].done)
            pthread_cond_wait(&task_done, &lock);
        pthread_mutex_unlock(&lock);

        if (fwrite(tasks[i].out, 1, tasks[i].outlen, stdout) != tasks[i].outlen)
            die("punzip: write failed");
        free(tasks[i].out);
    }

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
    free(nentries);

    if (fflush(stdout) != 0)
        die("punzip: write failed");
    return 0;
}
