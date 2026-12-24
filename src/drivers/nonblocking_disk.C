/*
     File        : nonblocking_disk.C
     Author      : Peter Vo
     Description : Disk that gives up the CPU while the device is busy.
*/

/*--------------------------------------------------------------------------*/
/* INCLUDES */
/*--------------------------------------------------------------------------*/

#include "assert.H"
#include "utils.H"
#include "console.H"
#include "nonblocking_disk.H"
#include "scheduler.H"
#include "system.H"

/*--------------------------------------------------------------------------*/
/* CONSTRUCTOR */
/*--------------------------------------------------------------------------*/

NonBlockingDisk::NonBlockingDisk(unsigned int _size)
  : SimpleDisk(_size) {
  head = 0;
  tail = 0;
  count = 0;
  owner = nullptr;
}

/*--------------------------------------------------------------------------*/
/* READ/WRITE */
/*--------------------------------------------------------------------------*/

void NonBlockingDisk::read(unsigned long _block_no, unsigned char * _buf) {
  acquire();
  SimpleDisk::read(_block_no, _buf);
  release();
}

void NonBlockingDisk::write(unsigned long _block_no, unsigned char * _buf) {
  acquire();
  SimpleDisk::write(_block_no, _buf);
  release();
}

void NonBlockingDisk::acquire() {
  Thread * me = Thread::CurrentThread();
  if (me == nullptr || System::SCHEDULER == nullptr) { // boot code, nothing to share with
    return;
  }
  // another thread is between issuing a command and moving its data, let it finish
  while (owner != nullptr && owner != me) {
    System::SCHEDULER->resume(me);
    System::SCHEDULER->yield();
  }
  owner = me;
}

void NonBlockingDisk::release() {
  owner = nullptr;
}

/*--------------------------------------------------------------------------*/
/* WAITING */
/*--------------------------------------------------------------------------*/

void NonBlockingDisk::wait_while_busy() {
  Thread * me = Thread::CurrentThread();
  if (me == nullptr || System::SCHEDULER == nullptr) { // no threads yet, plain polling
    SimpleDisk::wait_while_busy();
    return;
  }
  //give up cpu until scheduler sees the disk is ready
  while (is_busy()) {
    if (!System::SCHEDULER->has_ready()) { // nobody else can run, keep polling
      continue;
    }
    blocked_queue[tail] = me;
    tail = (tail + 1) % MAX_BLOCKED;
    count++;
    System::SCHEDULER->yield();
  }
}

void NonBlockingDisk::move_to_ready() {
  //release the first waiting thread after disk is ready
  if (count > 0 && !is_busy()) {
    Thread * next = blocked_queue[head];
    head = (head + 1) % MAX_BLOCKED;
    count--;
    System::SCHEDULER->resume(next);
  }
}
