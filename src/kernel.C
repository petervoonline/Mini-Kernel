/*
    File: kernel.C
    Description: Kernel entry point. Brings up interrupts, frame pools,
                 paging, the kernel heap, the scheduler, the disk and the
                 file system, then runs the self tests as concurrent threads
                 and reports the result.
                 Test routines are adapted from originals by R. Bettati.
*/

/*--------------------------------------------------------------------------*/
/* INCLUDES */
/*--------------------------------------------------------------------------*/

#include "machine.H"
#include "console.H"
#include "assert.H"
#include "utils.H"
#include "gdt.H"
#include "idt.H"
#include "irq.H"
#include "exceptions.H"
#include "interrupts.H"
#include "simple_timer.H"
#include "cont_frame_pool.H"
#include "page_table.H"
#include "paging_low.H"
#include "vm_pool.H"
#include "thread.H"
#include "scheduler.H"
#include "nonblocking_disk.H"
#include "file_system.H"
#include "file.H"
#include "system.H"

/*--------------------------------------------------------------------------*/
/* KERNEL HEAP */
/*--------------------------------------------------------------------------*/

typedef unsigned int size_t;

void * operator new (size_t size) {
    return (void *) System::KERNEL_HEAP->allocate((unsigned long) size);
}

void * operator new[] (size_t size) {
    return (void *) System::KERNEL_HEAP->allocate((unsigned long) size);
}

void operator delete (void * p) {
    System::KERNEL_HEAP->release((unsigned long) p);
}

void operator delete (void * p, size_t) {
    System::KERNEL_HEAP->release((unsigned long) p);
}

void operator delete[] (void * p) {
    System::KERNEL_HEAP->release((unsigned long) p);
}

void operator delete[] (void * p, size_t) {
    System::KERNEL_HEAP->release((unsigned long) p);
}

/*--------------------------------------------------------------------------*/
/* TEST REPORTING */
/*--------------------------------------------------------------------------*/

static int checks_passed = 0;
static int checks_failed = 0;

static void check(bool _ok, const char * _what) {
    if (_ok) {
        checks_passed++;
    } else {
        checks_failed++;
        Console::puts("[FAIL] "); Console::puts(_what); Console::puts("\n");
    }
}

static void report(const char * _test, int _failed_before) {
    Console::puts(checks_failed == _failed_before ? "[PASS] " : "[FAIL] ");
    Console::puts(_test); Console::puts("\n");
}

static void pass_on_CPU() {
    System::SCHEDULER->resume(Thread::CurrentThread());
    System::SCHEDULER->yield();
}

/*--------------------------------------------------------------------------*/
/* TEST: PAGE TABLE (runs before any VM pool is registered) */
/*--------------------------------------------------------------------------*/

static void test_page_table(unsigned long _start_address, int _n_references) {
    int failed_before = checks_failed;
    int * foo = (int *) _start_address;
    for (int i = 0; i < _n_references; i++) {
        foo[i] = i;
    }
    bool ok = true;
    for (int i = 0; i < _n_references; i++) {
        if (foo[i] != i) {
            ok = false;
        }
    }
    check(ok, "page table: values written past the shared region read back");
    report("page table demand paging", failed_before);
}

/*--------------------------------------------------------------------------*/
/* WORKER THREADS */
/*--------------------------------------------------------------------------*/

static const int N_WORKERS = 4;
static int workers_done = 0;

static VMPool * code_pool;

/* -- VM POOLS: allocate, touch, verify and release regions of growing size */

static void exercise_vm_pool(VMPool * _pool, bool _use_new, int _size1, int _size2) {
    for (int i = 1; i < _size1; i++) {
        int n = _size2 * i;
        int * arr = _use_new ? new int[n]
                             : (int *) _pool->allocate(n * sizeof(int));
        check(arr != nullptr, "vm pool: allocation succeeds");
        if (arr == nullptr) {
            return;
        }
        check(_pool->is_legitimate((unsigned long) arr), "vm pool: allocated address is legitimate");
        for (int j = 0; j < n; j++) {
            arr[j] = j;
        }
        bool ok = true;
        for (int j = n - 1; j >= 0; j--) {
            if (arr[j] != j) {
                ok = false;
            }
        }
        check(ok, "vm pool: values read back");
        if (_use_new) {
            delete[] arr;
        } else {
            _pool->release((unsigned long) arr);
        }
        check(!_pool->is_legitimate((unsigned long) arr), "vm pool: released address is not legitimate");
        pass_on_CPU();
    }
}

static void vm_worker() {
    int failed_before = checks_failed;
    exercise_vm_pool(code_pool, false, 50, 100);
    exercise_vm_pool(System::KERNEL_HEAP, true, 50, 100);
    report("vm pools (code pool + kernel heap via new/delete)", failed_before);
    workers_done++;
}

/* -- FILE SYSTEM: create, write, reopen, verify, delete; then persistence */

static void exercise_file_system(FileSystem * _fs, unsigned int _iteration_no) {
    const char * STRING1 = "01234567890123456789";
    const char * STRING2 = "abcdefghijabcdefghij";
    const char * first  = (_iteration_no % 2 == 0) ? STRING1 : STRING2;
    const char * second = (_iteration_no % 2 == 0) ? STRING2 : STRING1;

    check(_fs->CreateFile(1), "fs: create file 1");
    check(_fs->CreateFile(2), "fs: create file 2");
    check(!_fs->CreateFile(1), "fs: creating an existing file fails");
    {
        File file1(_fs, 1);
        File file2(_fs, 2);
        check(file1.Write(20, first) == 20, "fs: write file 1");
        check(file2.Write(20, second) == 20, "fs: write file 2");
    }
    {
        File file1(_fs, 1);
        File file2(_fs, 2);
        char result1[30];
        char result2[30];
        file1.Reset();
        file2.Reset();
        check(file1.Read(20, result1) == 20, "fs: read file 1");
        check(file2.Read(20, result2) == 20, "fs: read file 2");
        bool ok = true;
        for (int i = 0; i < 20; i++) {
            if (result1[i] != first[i] || result2[i] != second[i]) {
                ok = false;
            }
        }
        check(ok, "fs: contents match what was written");
        check(file1.EoF(), "fs: end of file after reading everything");
    }
    check(_fs->DeleteFile(1), "fs: delete file 1");
    check(_fs->LookupFile(1) == nullptr, "fs: file 1 gone");
    check(_fs->DeleteFile(2), "fs: delete file 2");
    check(_fs->LookupFile(2) == nullptr, "fs: file 2 gone");
}

static void test_persistence() {
    const char * MESSAGE = "survives a remount";
    check(System::FILE_SYSTEM->CreateFile(7), "fs: create file 7");
    {
        File f(System::FILE_SYSTEM, 7);
        f.Write(18, MESSAGE);
    }
    // unmount by destroying the file system, then mount a fresh one
    delete System::FILE_SYSTEM;
    System::FILE_SYSTEM = new FileSystem();
    check(System::FILE_SYSTEM->Mount((SimpleDisk *) System::DISK), "fs: remount");
    {
        File f(System::FILE_SYSTEM, 7);
        char buf[20];
        check(f.Read(18, buf) == 18, "fs: read after remount");
        bool same = true;
        for (int i = 0; i < 18; i++) {
            if (buf[i] != MESSAGE[i]) {
                same = false;
            }
        }
        check(same, "fs: contents survive remount");
    }
    check(System::FILE_SYSTEM->DeleteFile(7), "fs: delete file 7");
}

static void fs_worker() {
    int failed_before = checks_failed;
    check(FileSystem::Format((SimpleDisk *) System::DISK, (1 MB)), "fs: format");
    check(System::FILE_SYSTEM->Mount((SimpleDisk *) System::DISK), "fs: mount");
    for (unsigned int j = 0; j < 30; j++) {
        exercise_file_system(System::FILE_SYSTEM, j);
        pass_on_CPU();
    }
    test_persistence();
    report("file system (30 iterations + remount)", failed_before);
    workers_done++;
}

/* -- RAW DISK: blocks past the 1 MB file system, round trip through the disk */

static void disk_worker() {
    int failed_before = checks_failed;
    const unsigned long FIRST_BLOCK = (2 MB) / SimpleDisk::BLOCK_SIZE;
    unsigned char buf[SimpleDisk::BLOCK_SIZE];
    for (unsigned long b = FIRST_BLOCK; b < FIRST_BLOCK + 16; b++) {
        for (unsigned int i = 0; i < SimpleDisk::BLOCK_SIZE; i++) {
            buf[i] = (unsigned char)(b + i);
        }
        System::DISK->write(b, buf);
        pass_on_CPU();
    }
    bool ok = true;
    for (unsigned long b = FIRST_BLOCK; b < FIRST_BLOCK + 16; b++) {
        System::DISK->read(b, buf);
        for (unsigned int i = 0; i < SimpleDisk::BLOCK_SIZE; i++) {
            if (buf[i] != (unsigned char)(b + i)) {
                ok = false;
            }
        }
        pass_on_CPU();
    }
    check(ok, "disk: blocks read back as written");
    report("non-blocking disk raw block I/O", failed_before);
    workers_done++;
}

/* -- TICKER: pure CPU thread, shows the threads interleaving */

static void ticker_worker() {
    for (int i = 0; i < 5; i++) {
        Console::puts("ticker: burst "); Console::puti(i); Console::puts("\n");
        pass_on_CPU();
    }
    report("scheduler round trip (ticker)", checks_failed);
    workers_done++;
}

/* -- COORDINATOR: waits for the workers, then reports and shuts down */

static void coordinator() {
    while (workers_done < N_WORKERS) {
        pass_on_CPU();
    }
    pass_on_CPU(); // lets the scheduler free the last finished worker

    Console::puts("\n== ");
    Console::puti(checks_passed); Console::puts(" checks passed, ");
    Console::puti(checks_failed); Console::puts(" failed\n");
    if (checks_failed == 0) {
        Console::puts("ALL TESTS PASSED\n");
    } else {
        Console::puts("SOME TESTS FAILED\n");
    }
    Machine::shutdown(checks_failed == 0);
}

/*--------------------------------------------------------------------------*/
/* MAIN ENTRY INTO THE OS */
/*--------------------------------------------------------------------------*/

int main() {

    GDT::init();
    Console::init();
    IDT::init();
    ExceptionHandler::init_dispatcher();
    IRQ::init();
    InterruptHandler::init_dispatcher();

    Console::redirect_output(true);

    /* -- EXCEPTION HANDLERS -- */

    class DBZ_Handler : public ExceptionHandler {
    public:
        virtual void handle_exception(REGS * _regs) {
            Console::puts("DIVISION BY ZERO!\n");
            abort();
        }
    } dbz_handler;
    ExceptionHandler::register_handler(0, &dbz_handler);

    class PageFault_Handler : public ExceptionHandler {
    public:
        virtual void handle_exception(REGS * _regs) {
            PageTable::handle_fault(_regs);
        }
    } pagefault_handler;
    ExceptionHandler::register_handler(14, &pagefault_handler);

    /* -- INTERRUPT HANDLERS -- */

    SimpleTimer timer(100); /* ticks every 10ms */
    System::TIMER = &timer;
    InterruptHandler::register_handler(0, &timer);

    // the disk is polled, its completion interrupts carry no extra information
    class Disk_Silencer : public InterruptHandler {
    public:
        virtual void handle_interrupt(REGS * _regs) { }
    } disk_silencer;
    InterruptHandler::register_handler(14, &disk_silencer);
    InterruptHandler::register_handler(15, &disk_silencer);

    /* -- FRAME POOLS -- */

    ContFramePool kernel_mem_pool(System::KERNEL_POOL_START_FRAME,
                                  System::KERNEL_POOL_SIZE,
                                  0);
    unsigned long n_info_frames = ContFramePool::needed_info_frames(System::PROCESS_POOL_SIZE);
    unsigned long process_mem_pool_info_frame = kernel_mem_pool.get_frames(n_info_frames);
    ContFramePool process_mem_pool(System::PROCESS_POOL_START_FRAME,
                                   System::PROCESS_POOL_SIZE,
                                   process_mem_pool_info_frame);
    process_mem_pool.mark_inaccessible(System::MEM_HOLE_START_FRAME, System::MEM_HOLE_SIZE);
    System::KERNEL_FRAME_POOL = &kernel_mem_pool;
    System::PROCESS_FRAME_POOL = &process_mem_pool;

    /* -- PAGING -- */

    PageTable::init_paging(&kernel_mem_pool, &process_mem_pool, System::SHARED_SIZE);
    PageTable page_table;
    page_table.load();
    PageTable::enable_paging();
    System::PAGE_TABLE = &page_table;

    test_page_table(4 MB, 2 KB);

    /* -- KERNEL HEAP: new/delete work from here on -- */

    VMPool kernel_heap(System::HEAP_START, System::HEAP_SIZE, &process_mem_pool, &page_table);
    System::KERNEL_HEAP = &kernel_heap;

    code_pool = new VMPool(512 MB, 256 MB, &process_mem_pool, &page_table);

    /* -- DEVICES, SCHEDULER, FILE SYSTEM -- */

    System::DISK = new NonBlockingDisk(System::DISK_SIZE);
    System::SCHEDULER = new Scheduler();
    System::FILE_SYSTEM = new FileSystem();

    Machine::enable_interrupts();

    Console::puts("Kernel is up. Starting test threads.\n\n");

    /* -- THREADS -- */

    const unsigned int STACK_FRAMES = 4; /* 16 KB each */
    Thread * main_thread = new Thread(coordinator, STACK_FRAMES);
    System::SCHEDULER->add(new Thread(vm_worker, STACK_FRAMES));
    System::SCHEDULER->add(new Thread(fs_worker, STACK_FRAMES));
    System::SCHEDULER->add(new Thread(disk_worker, STACK_FRAMES));
    System::SCHEDULER->add(new Thread(ticker_worker, STACK_FRAMES));

    Thread::dispatch_to(main_thread);

    assert(false); /* dispatch_to from the boot context never returns */
    return 1;
}
