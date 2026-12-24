/*
 File: scheduler.C
 
 Author: Peter Vo
 Date: 11/20/2026
 
 */

/*--------------------------------------------------------------------------*/
/* DEFINES */
/*--------------------------------------------------------------------------*/

/* -- (none) -- */

/*--------------------------------------------------------------------------*/
/* INCLUDES */
/*--------------------------------------------------------------------------*/

#include "scheduler.H"
#include "thread.H"
#include "console.H"
#include "utils.H"
#include "assert.H"
#include "system.H"
#include "nonblocking_disk.H"

/*--------------------------------------------------------------------------*/
/* DATA STRUCTURES */
/*--------------------------------------------------------------------------*/

/*--------------------------------------------------------------------------*/
/* CONSTANTS */
/*--------------------------------------------------------------------------*/

/* -- (none) -- */

/*--------------------------------------------------------------------------*/
/* FORWARDS */
/*--------------------------------------------------------------------------*/

/* -- (none) -- */

/*--------------------------------------------------------------------------*/
/* METHODS FOR CLASS   S c h e d u l e r  */
/*--------------------------------------------------------------------------*/

Scheduler::Scheduler() {
  // set up ready queue
  head = 0;
  tail = 0;
  count = 0;
  zombie = nullptr;
  Console::puts("Constructed Scheduler.\n");
}

void Scheduler::free_zombie() {
  if (zombie != nullptr && zombie != Thread::CurrentThread()) { 
    delete zombie;
    zombie = nullptr;
  }
}

void Scheduler::yield() {
  //  disable interrupts while changing the ready queue
  bool was_enabled = Machine::interrupts_enabled();
  if (was_enabled) {
    Machine::disable_interrupts();
  }

  free_zombie();
  // check the disk each time the cpu changes threads
  if (System::DISK != nullptr) {
    System::DISK->move_to_ready();
  }
  // if no other thread is ready, current thread continues running
  if (count == 0) {
    if (was_enabled) {
      Machine::enable_interrupts();
    }
    return;
  }
  // choose thread at head of queue
  Thread * next = ready_queue[head];
  head = (head + 1) % MAX_THREADS;
  count--;
  Thread::dispatch_to(next);

  if (was_enabled) {
    Machine::enable_interrupts();
  }
}

void Scheduler::resume(Thread * _thread) {
  // disable interrupts while changing the ready queue
  bool was_enabled = Machine::interrupts_enabled();
  if (was_enabled) {
    Machine::disable_interrupts();
  }

  free_zombie();
  // add thread to the tail of the queue
  ready_queue[tail] = _thread;
  tail = (tail + 1) % MAX_THREADS;
  count++;

  if (was_enabled) {
    Machine::enable_interrupts();
  }
}

bool Scheduler::has_ready() {
  return count > 0;
}

void Scheduler::add(Thread * _thread) {
  resume(_thread);
}

void Scheduler::terminate(Thread * _thread) {
  // disable interrupts while changing the ready queue
  bool was_enabled = Machine::interrupts_enabled();
  if (was_enabled) {
    Machine::disable_interrupts();
  }

  free_zombie();
  if (_thread == Thread::CurrentThread()) { // thread is ending itself
    zombie = _thread;
    yield();
    // ready queue is empty
    Console::puts("No threads left to run\n");
    for (;;);
  }
  // remove the thread from the ready queue 
  for (int i = 0; i < count; i++) {
    if (ready_queue[(head + i) % MAX_THREADS] == _thread) {
      // shift the threads behind it forward by one
      for (int j = i; j < count - 1; j++) {
        ready_queue[(head + j) % MAX_THREADS] = ready_queue[(head + j + 1) % MAX_THREADS];
      }
      tail = (tail - 1 + MAX_THREADS) % MAX_THREADS;
      count--;
      break;
    }
  }
  delete _thread;

  if (was_enabled) {
    Machine::enable_interrupts();
  }
}
