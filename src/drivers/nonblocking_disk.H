/*
     File        : nonblocking_disk.H
     Author      : Peter Vo
     Description : Disk that gives up the CPU while the device is busy.
*/

#ifndef _NONBLOCKING_DISK_H_
#define _NONBLOCKING_DISK_H_

/*--------------------------------------------------------------------------*/
/* INCLUDES */
/*--------------------------------------------------------------------------*/

#include "simple_disk.H"
#include "thread.H"

/*--------------------------------------------------------------------------*/
/* N o n B l o c k i n g D i s k  */
/*--------------------------------------------------------------------------*/

class NonBlockingDisk : public SimpleDisk {
public:
   NonBlockingDisk(unsigned int _size);
   /* Creates a NonBlockingDisk device with the given size connected to the
      MASTER slot of the primary ATA controller. */

   void read(unsigned long _block_no, unsigned char * _buf) override;
   void write(unsigned long _block_no, unsigned char * _buf) override;
   /* One thread at a time owns the controller for a whole block transfer. */

   void move_to_ready(); //move a waiting thread back to the ready queue once the disk is ready

protected:
   void wait_while_busy() override; //wait in the blocked queue instead of spinning

private:
   static const int MAX_BLOCKED = 32; //max threads in blocked queue
   Thread * blocked_queue[MAX_BLOCKED]; //threads waiting on the disk
   int head; //index of the next thread to release
   int tail; //index of the next free slot
   int count; //number of waiting threads

   Thread * owner; //thread in the middle of a transfer, or nullptr
   void acquire();
   void release();
};

#endif
