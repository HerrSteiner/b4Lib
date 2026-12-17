/* SPDX-License-Identifier: MIT
   The audio callback owns the circular history. Pd's clock and perform
   routines are serialized by Pd. Only the snapshot crosses threads. */
#ifndef B4_EQ5_ANALYZER_H
#define B4_EQ5_ANALYZER_H
#include "eq5_dsp.h"
#include <stdlib.h>
#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <process.h>
#else
#include <pthread.h>
#endif

#define FFT_SIZE 4096
#define POINTS 256
typedef struct {
    float ring[2][FFT_SIZE];
    int head, fresh;
} History;

typedef struct {
#ifdef _WIN32
    HANDLE thread;
    CRITICAL_SECTION mutex;
    CONDITION_VARIABLE wake;
#else
    pthread_t thread;
    pthread_mutex_t mutex;
    pthread_cond_t wake;
#endif
    int stop, busy, ready, channels, epoch;
    double rate, release;
    float snapshot[2][FFT_SIZE];
    float level[2][POINTS];
    char result[2][2 * POINTS + 1];
    double real[FFT_SIZE], imag[FFT_SIZE], window[FFT_SIZE];
    double cosine[FFT_SIZE / 2], sine[FFT_SIZE / 2];
    unsigned reversed[FFT_SIZE];
} Analyzer;

static void prepare_fft(Analyzer *a)
{
    for (unsigned i = 0; i < FFT_SIZE; i++) {
        unsigned n = i, reverse = 0;
        for (int bit = 1; bit < FFT_SIZE; bit *= 2) {
            reverse = 2 * reverse + (n & 1);
            n >>= 1;
        }
        a->reversed[i] = reverse;
        double angle = 2 * EQ_PI * i / FFT_SIZE;
        a->window[i] = (1 - cos(angle)) * 2 / FFT_SIZE;
        if (i < FFT_SIZE / 2) {
            a->cosine[i] = cos(angle);
            a->sine[i] = -sin(angle);
        }
    }
}

static void analyze_channel(Analyzer *a, int ch)
{
    double *re = a->real, *im = a->imag;
    memset(im, 0, sizeof a->imag);
    for (int i = 0; i < FFT_SIZE; i++)
        re[a->reversed[i]] = a->snapshot[ch][i] * a->window[i];
    for (int span = 2; span <= FFT_SIZE; span *= 2) {
        int half = span / 2, step = FFT_SIZE / span;
        for (int base = 0; base < FFT_SIZE; base += span) {
            for (int j = 0; j < half; j++) {
                int l = base + j, r = l + half, k = j * step;
                double u = a->cosine[k] * re[r] - a->sine[k] * im[r];
                double v = a->cosine[k] * im[r] + a->sine[k] * re[r];
                re[r] = re[l] - u;
                im[r] = im[l] - v;
                re[l] += u;
                im[l] += v;
            }
        }
    }
    for (int i = 0; i <= FFT_SIZE / 2; i++)
        re[i] = sq(re[i]) + sq(im[i]);
    double ratio = pow(top_hz(a->rate) / 20, 1.0 / (POINTS - 1));
    double halfstep = sqrt(ratio), bin = 20 * FFT_SIZE / a->rate;
    const char hex[] = "0123456789abcdef";
    for (int i = 0; i < POINTS; i++, bin *= ratio) {
        int j = (int)bin;
        double peak = re[j] + (bin - j) * (re[j + 1] - re[j]);
        int end = (int)fmin(FFT_SIZE / 2, bin * halfstep);
        for (int k = (int)ceil(bin / halfstep); k <= end; k++)
            peak = fmax(peak, re[k]);
        double value = clip(1 + log10(fmax(peak, 1e-10)) / 9, 0, 1);
        value = fmax(value, a->level[ch][i] * a->release);
        a->level[ch][i] = (float)value;
        int code = (int)(255 * value + 0.5);
        a->result[ch][2 * i] = hex[code >> 4];
        a->result[ch][2 * i + 1] = hex[code & 15];
    }
}

#ifdef _WIN32
static void lock_worker(Analyzer *a)
{
    EnterCriticalSection(&a->mutex);
}
static void unlock_worker(Analyzer *a)
{
    LeaveCriticalSection(&a->mutex);
}
static int try_worker(Analyzer *a)
{
    return TryEnterCriticalSection(&a->mutex);
}
static void notify_worker(Analyzer *a)
{
    WakeConditionVariable(&a->wake);
}
static void wait_worker(Analyzer *a)
{
    SleepConditionVariableCS(&a->wake, &a->mutex, INFINITE);
}
static unsigned __stdcall worker(void *arg)
#else
static void lock_worker(Analyzer *a)
{
    pthread_mutex_lock(&a->mutex);
}
static void unlock_worker(Analyzer *a)
{
    pthread_mutex_unlock(&a->mutex);
}
static int try_worker(Analyzer *a)
{
    return !pthread_mutex_trylock(&a->mutex);
}
static void notify_worker(Analyzer *a)
{
    pthread_cond_signal(&a->wake);
}
static void wait_worker(Analyzer *a)
{
    pthread_cond_wait(&a->wake, &a->mutex);
}
static void *worker(void *arg)
#endif
{
    Analyzer *a = arg;
    int epoch = -1;
    prepare_fft(a);
    lock_worker(a);
    for (;;) {
        while (!a->busy && !a->stop)
            wait_worker(a);
        if (a->stop)
            break;
        unlock_worker(a);
        if (epoch != a->epoch) {
            memset(a->level, 0, sizeof a->level);
            epoch = a->epoch;
        }
        for (int i = 0; i < a->channels; i++)
            analyze_channel(a, i);
        lock_worker(a);
        a->ready = 1;
        a->busy = 0;
    }
    unlock_worker(a);
    return 0;
}

static Analyzer *create_worker(int channels)
{
    Analyzer *a = calloc(1, sizeof *a);
    if (!a)
        return NULL;
    a->channels = channels;
#ifdef _WIN32
    InitializeCriticalSection(&a->mutex);
    InitializeConditionVariable(&a->wake);
    a->thread = (HANDLE)_beginthreadex(NULL, 0, worker, a, 0, NULL);
    if (a->thread)
        return a;
    DeleteCriticalSection(&a->mutex);
#else
    if (!pthread_mutex_init(&a->mutex, NULL)) {
        if (!pthread_cond_init(&a->wake, NULL)) {
            if (!pthread_create(&a->thread, NULL, worker, a))
                return a;
            pthread_cond_destroy(&a->wake);
        }
        pthread_mutex_destroy(&a->mutex);
    }
#endif
    free(a);
    return NULL;
}
static void destroy_worker(Analyzer *a)
{
    if (!a)
        return;
    lock_worker(a);
    a->stop = 1;
    notify_worker(a);
    unlock_worker(a);
#ifdef _WIN32
    WaitForSingleObject(a->thread, INFINITE);
    CloseHandle(a->thread);
    DeleteCriticalSection(&a->mutex);
#else
    pthread_join(a->thread, NULL);
    pthread_cond_destroy(&a->wake);
    pthread_mutex_destroy(&a->mutex);
#endif
    free(a);
}

/* Never wait for the worker. A slow display can lose a frame, but cannot
   accumulate work. No Pd API is called while holding the worker lock. */
static int exchange_frame(Analyzer *a, History *history, int epoch, double rate, int fps,
                          char output[2][2 * POINTS + 1])
{
    if (!try_worker(a))
        return 0;
    int ready = a->ready && a->epoch == epoch;
    if (ready)
        memcpy(output, a->result, sizeof a->result);
    a->ready = 0;
    if (history->fresh && !a->busy) {
        int first = FFT_SIZE - history->head;
        for (int i = 0; i < a->channels; i++) {
            memcpy(a->snapshot[i], history->ring[i] + history->head, first * sizeof(float));
            memcpy(a->snapshot[i] + first, history->ring[i], history->head * sizeof(float));
        }
        history->fresh = 0;
        a->rate = rate;
        a->release = exp(-1.0 / (fps * 0.30));
        a->epoch = epoch;
        a->busy = 1;
        notify_worker(a);
    }
    unlock_worker(a);
    return ready;
}
#endif
