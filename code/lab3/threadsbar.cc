#include <stdio.h>

#include "copyright.h"
#include "system.h"
#include "synch.h"

#define N_THREADS  10    // the number of threads
#define N_TICKS    1000  // the number of ticks to advance simulated time


Semaphore* barrier = new Semaphore("barrier", 0);
Semaphore* mutex = new Semaphore("mutex", 1);
int count = 0;

void MakeTicks()
{
    for (int i = 0; i < N_TICKS; i++) {
        interrupt->OneTick(); // 调用OneTick()推进时间片
    }
}


void BarThread(_int which)
{
    MakeTicks();
    printf("=========== Thread %d rendezvous ===========\n", which);

    mutex->P();  // mutex.wait()
    int myCount = ++count;
    DEBUG('o', "Thread %d incremented count to %d\n", which, count);
    mutex->V();  // mutex.signal()

    DEBUG('o', "Thread %d find count at %d\n", which, count);
    if (myCount == N_THREADS) {
        printf(">>>>>>>>>>> Thread %d is the last <<<<<<<<<<<\n", which);
        barrier->V();  // barrier.signal()
    }

    DEBUG('o', "Thread %d is about to wait at barrier\n", which);
    barrier->P();  // barrier.wait()
    barrier->V();  // barrier.signal()

    printf("=========== Thread %d critical point ===========\n", which);

}


void ThreadsBarrier()
{
    // Create and fork N_THREADS threads 
    for(int i = 0; i < N_THREADS; i++) {
        Thread *threads = new Thread("barrier thread " + i);
        threads->Fork(BarThread, i);
    };
}