/*
    File: system.H
    Description: Memory layout and the global kernel components.
                 Based on the System class by R. Bettati.
*/

#ifndef SYSTEM_H
#define SYSTEM_H

/*--------------------------------------------------------------------------*/
/* DEFINES */
/*--------------------------------------------------------------------------*/

#define GB * (0x1 << 30)
#define MB * (0x1 << 20)
#define KB * (0x1 << 10)

/*--------------------------------------------------------------------------*/
/* FORWARDS */
/*--------------------------------------------------------------------------*/

class ContFramePool;
class PageTable;
class VMPool;
class NonBlockingDisk;
class Scheduler;
class FileSystem;
class SimpleTimer;

/*--------------------------------------------------------------------------*/
/* S y s t e m */
/*--------------------------------------------------------------------------*/

class System {
public:
    /* -- PHYSICAL MEMORY
       0 - 1 MB    BIOS, video memory
       1 - 2 MB    kernel image and boot stack
       2 - 4 MB    kernel frame pool (identity mapped, holds thread stacks)
       4 - 32 MB   process frame pool (backs page tables and VM pools)
       15 - 16 MB  hole, marked inaccessible
       The first 4 MB are identity mapped and shared. */
    static const unsigned long KERNEL_POOL_START_FRAME  = (2 MB) / 4096;
    static const unsigned long KERNEL_POOL_SIZE         = (2 MB) / 4096;
    static const unsigned long PROCESS_POOL_START_FRAME = (4 MB) / 4096;
    static const unsigned long PROCESS_POOL_SIZE        = (28 MB) / 4096;
    static const unsigned long MEM_HOLE_START_FRAME     = (15 MB) / 4096;
    static const unsigned long MEM_HOLE_SIZE            = (1 MB) / 4096;
    static const unsigned long SHARED_SIZE              = (4 MB);

    /* -- VIRTUAL MEMORY */
    static const unsigned long HEAP_START = (1 GB);     // backs new/delete
    static const unsigned long HEAP_SIZE  = (256 MB);

    /* -- DISK */
    static const unsigned int DISK_SIZE = (10 MB);

    /* -- COMPONENTS, set up in kernel.C */
    static ContFramePool   * KERNEL_FRAME_POOL;
    static ContFramePool   * PROCESS_FRAME_POOL;
    static PageTable       * PAGE_TABLE;
    static VMPool          * KERNEL_HEAP;
    static SimpleTimer     * TIMER;
    static NonBlockingDisk * DISK;
    static Scheduler       * SCHEDULER;
    static FileSystem      * FILE_SYSTEM;
};

#endif
