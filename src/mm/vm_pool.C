/*
 File: vm_pool.C
 
 Author:
 Date  : 2024/09/20
 
 */

/*--------------------------------------------------------------------------*/
/* DEFINES */
/*--------------------------------------------------------------------------*/

/* -- (none) -- */

/*--------------------------------------------------------------------------*/
/* INCLUDES */
/*--------------------------------------------------------------------------*/

#include "vm_pool.H"
#include "page_table.H"
#include "console.H"
#include "utils.H"
#include "assert.H"
#include "debug.H"

/*--------------------------------------------------------------------------*/
/* DATA STRUCTURES */
/*--------------------------------------------------------------------------*/

/* -- (none) -- */

/*--------------------------------------------------------------------------*/
/* CONSTANTS */
/*--------------------------------------------------------------------------*/

/* -- (none) -- */

/*--------------------------------------------------------------------------*/
/* FORWARDS */
/*--------------------------------------------------------------------------*/

/* -- (none) -- */

/*--------------------------------------------------------------------------*/
/* METHODS FOR CLASS   V M P o o l */
/*--------------------------------------------------------------------------*/

VMPool::VMPool(unsigned long  _base_address,
               unsigned long  _size,
               ContFramePool *_frame_pool,
               PageTable     *_page_table) {
    base_address = _base_address;
    size = _size;
    frame_pool = _frame_pool;
    page_table = _page_table;

    // map region arrays to the first page of the pool
    alloc_base = (unsigned long *) base_address;
    alloc_length = alloc_base + MAX_REGIONS;
    free_base = alloc_length + MAX_REGIONS;
    free_length = free_base + MAX_REGIONS;
    n_alloc = 0;
    n_free = 0;

    // register before touching the first page so page fault pass legitimate check
    page_table->register_pool(this);

    // mark first page as allocated
    alloc_base[0] = base_address;
    alloc_length[0] = Machine::PAGE_SIZE;
    n_alloc = 1;

    // mark remaning pool as free region
    free_base[0] = base_address + Machine::PAGE_SIZE;
    free_length[0] = size - Machine::PAGE_SIZE;
    n_free = 1;
    Console::puts("Constructed VMPool object.\n");
}

unsigned long VMPool::allocate(unsigned long _size) {
    if (_size == 0) { // nothing to allocate
        return 0;
    }

    // round up to whole pages
    unsigned long n_pages = _size / Machine::PAGE_SIZE + (_size % Machine::PAGE_SIZE > 0 ? 1 : 0);
    unsigned long need = n_pages * Machine::PAGE_SIZE;

    if (n_alloc == MAX_REGIONS) { // allocated list is full
        return 0;
    }

    // loop through free regions, take the first one big enough
    for (unsigned int i = 0; i < n_free; i++) {
        if (free_length[i] >= need) {
            unsigned long start = free_base[i];

            // add to allocated list
            alloc_base[n_alloc] = start;
            alloc_length[n_alloc] = need;
            n_alloc++;

            free_base[i] = free_base[i] + need; // shrink the free region from the front
            free_length[i] = free_length[i] - need;

            if (free_length[i] == 0) { // free region used up, move the last one into its slot
                free_base[i] = free_base[n_free - 1];
                free_length[i] = free_length[n_free - 1];
                n_free--;
            }

            KLOG("Allocated region of memory.\n");
            return start;
        }
    }
    return 0;
}

void VMPool::release(unsigned long _start_address) {
    assert(_start_address != base_address); // first page holds the arrays, never release it

    // find the region with this start address
    unsigned int j = 0;
    while (j < n_alloc && alloc_base[j] != _start_address) {
        j++;
    }
    assert(j < n_alloc); // error out if region not found

    unsigned long length = alloc_length[j];

    // free every page in the region
    for (unsigned long addr = _start_address; addr < _start_address + length; addr = addr + Machine::PAGE_SIZE) {
        page_table->free_page(addr / Machine::PAGE_SIZE);
    }

    // add to free list
    assert(n_free < MAX_REGIONS);
    free_base[n_free] = _start_address;
    free_length[n_free] = length;
    n_free++;

    // remove from allocated list, move the last one into its slot
    alloc_base[j] = alloc_base[n_alloc - 1];
    alloc_length[j] = alloc_length[n_alloc - 1];
    n_alloc--;
    KLOG("Released region of memory.\n");
}

bool VMPool::is_legitimate(unsigned long _address) {
    if (_address >= base_address && _address < base_address + Machine::PAGE_SIZE) { // first page, no regions recorded yet
        return true;
    }
    // loop through allocated regions
    for (unsigned int j = 0; j < n_alloc; j++) {
        if (_address >= alloc_base[j] && _address < alloc_base[j] + alloc_length[j]) { // address is inside this region
            return true;
        }
    }
    return false;
}

