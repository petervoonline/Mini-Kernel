/*
    File: page_table.C

    Author: Peter Vo
    Date  : 10/2/2026

    Description: Basic Paging.

*/

#include "assert.H"
#include "exceptions.H"
#include "console.H"
#include "paging_low.H"
#include "page_table.H"
#include "debug.H"

PageTable * PageTable::current_page_table = nullptr;
unsigned int PageTable::paging_enabled = 0;
ContFramePool * PageTable::kernel_mem_pool = nullptr;
ContFramePool * PageTable::process_mem_pool = nullptr;
unsigned long PageTable::shared_size = 0;



void PageTable::init_paging(ContFramePool * _kernel_mem_pool,
                            ContFramePool * _process_mem_pool,
                            const unsigned long _shared_size)
{
   kernel_mem_pool = _kernel_mem_pool;
   process_mem_pool = _process_mem_pool;
   shared_size = _shared_size;
   Console::puts("Initialized Paging System\n");
}

unsigned long * PageTable::PDE_address(unsigned long addr)
{
   unsigned long page_dir_index = addr >> 22;  //which directory entry
   return (unsigned long * ) (0xFFFFF000 | (page_dir_index << 2));
}


unsigned long * PageTable::PTE_address(unsigned long addr)
{
   unsigned long page_tbl_index = addr >> 22; //page table
   unsigned long entry = (addr >> 12) & 0x3FF; //entry inside the table
   return (unsigned long * ) (0xFFC00000 | (page_tbl_index << 12) | (entry << 2));
}

PageTable::PageTable()
{
   // page directory 
   unsigned long page_directory_frame = process_mem_pool->get_frames(1);
   page_directory = (unsigned long *) (page_directory_frame * PAGE_SIZE);
   
   //first page table
   unsigned long page_tbl_frame =  process_mem_pool->get_frames(1);
   unsigned long * first_page_tbl = (unsigned long *) (page_tbl_frame * PAGE_SIZE);
   
   // assign each entry of first page table, number of entries is shared_size / page_size
   for (unsigned int i = 0; i < (shared_size/PAGE_SIZE); i++) {
      first_page_tbl[i] = (i*PAGE_SIZE) | 0x3; // setting read/write and presetn bits on
   }

   // assign all etnries of page directory
   page_directory[0] = ((unsigned long) first_page_tbl) | 0x3;
   for (unsigned int i = 1; i < ENTRIES_PER_PAGE; i++) {
      if (i == ENTRIES_PER_PAGE - 1) {
         page_directory[i] = ((unsigned long) page_directory) | 0x3;
         break;
      }
      page_directory[i] = 0;
   }
   n_pools = 0;
   Console::puts("Constructed Page Table object\n");
}

void PageTable::load()
{
   write_cr3((unsigned long) page_directory); // write the page directory address into cr3
   current_page_table = this; // setting to the correct current page table
   Console::puts("Loaded page table\n");
}

void PageTable::enable_paging()
{
   unsigned long cr0_val = read_cr0() | 0x80000000; // read the value at cr0 and OR 31st bit with 1
   write_cr0(cr0_val);
   paging_enabled = 1;  // set the paging flag
   Console::puts("Enabled paging\n");
}

void PageTable::handle_fault(REGS * _r)
{
   unsigned long fault_addr = read_cr2(); // get the faulting address

   // present bit set in the error code means a protection fault, not a missing page
   if (_r->err_code & 0x1) {
      Console::puts("protection fault at "); Console::putui(fault_addr); Console::puts("\n");
      abort();
   }

   // check if address belong to any pool
   if ((current_page_table->n_pools) > 0) {
      bool legit = false;
      for (unsigned int i = 0; i < current_page_table->n_pools; i++) {
         if (current_page_table->pools[i]->is_legitimate(fault_addr)) { //found pool with the addr
            legit = true;
            break;
         }
      }
      if (not legit) { //address found in no pools
         Console::puts("invalid memory access at "); Console::putui(fault_addr); Console::puts("\n");
         assert(false);
      }
   }
   // get the pointer for the index of the entry the directory
   unsigned long * pde = current_page_table->PDE_address(fault_addr);
   // / get the pointer for the index of the entry inside the page table
   unsigned long * pte = current_page_table->PTE_address(fault_addr); 

   if ((*pde & 0x1) == 0) { // presetn bit is 0, no page table yet
      // create new page table for 4mb region
      unsigned long new_tbl_frame = process_mem_pool->get_frames(1);
      *pde = (new_tbl_frame * PAGE_SIZE) | 0x3;
      unsigned long * new_table = current_page_table->PTE_address(fault_addr & 0xFFC00000);
      // Clearing the requested frame
      for (unsigned int i = 0; i < ENTRIES_PER_PAGE; i ++) {
         new_table[i] = 0;
      }
   }
   unsigned long new_frame = process_mem_pool->get_frames(1); // request frames from process pool
  *pte = (new_frame * PAGE_SIZE) | 0x3; // update the page with the final address
   KLOG("Handled page fault\n");
}

void PageTable::register_pool(VMPool * _vm_pool)
{  
   assert(n_pools < MAX_POOLS); // error out if past the end of the array
   pools[n_pools] = _vm_pool; // store pool the next free slot
   n_pools++; // one more pool registered
   KLOG("registered VM pool\n");
}

void PageTable::free_page(unsigned long _page_no) {
   unsigned long addr = _page_no * PAGE_SIZE; // assign logical address
   unsigned long * pde  = PDE_address(addr);
   if ((*pde & 0x1) == 0) { // no page table
      return; 
   }
   unsigned long * pte  = PTE_address(addr);
   if ((*pte & 0x1) == 0 ) { // page never touched, no frame to free
      return;
   }                 
   unsigned long frame_no = (*pte & 0xFFFFF000) >> 12; // assign frame number
   ContFramePool::release_frames(frame_no); 
   *pte = 0; 
   write_cr3(read_cr3()); // flush the TLB 
   KLOG("freed page\n");
}
