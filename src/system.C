/*
    File: system.C
    Description: Storage for the global kernel components.
*/

#include "system.H"

ContFramePool   * System::KERNEL_FRAME_POOL  = nullptr;
ContFramePool   * System::PROCESS_FRAME_POOL = nullptr;
PageTable       * System::PAGE_TABLE         = nullptr;
VMPool          * System::KERNEL_HEAP        = nullptr;
SimpleTimer     * System::TIMER              = nullptr;
NonBlockingDisk * System::DISK               = nullptr;
Scheduler       * System::SCHEDULER          = nullptr;
FileSystem      * System::FILE_SYSTEM        = nullptr;
