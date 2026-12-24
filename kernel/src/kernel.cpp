#include <stdint.h>
#include <stddef.h>

namespace {
constexpr uint64_t start_id[4] = {0xf6b8f4b39de7d1aeULL,0xfab91a6940fcb9cfULL,0x785c6ed015d3e316ULL,0x181e920a7852b9d9ULL};
constexpr uint64_t end_id[2] = {0xadc0e0531bb10d03ULL,0x9572709f31764c62ULL};
constexpr uint64_t base_id[2] = {0xf9562b2d5c95a6c8ULL,0x6a7b384944536bdcULL};
constexpr uint64_t fb_id[2] = {0x9d5827dcd881dd75ULL,0xa3148604f6fab11bULL};
constexpr uint64_t mm_id[2] = {0x67cf3d9d378a806fULL,0xe304acdfc50c3c62ULL};

struct Framebuffer;
struct FramebufferResponse { uint64_t revision, count; Framebuffer **framebuffers; };
struct FramebufferRequest { uint64_t id[4]; uint64_t revision; FramebufferResponse *response; };
struct Framebuffer {
    void *address;
    uint64_t width, height, pitch;
    uint16_t bpp;
    uint8_t memory_model, red_size, red_shift, green_size, green_shift, blue_size, blue_shift;
    uint8_t unused[7];
    uint64_t edid_size;
    void *edid;
    uint64_t mode_count;
    void **modes;
    uint64_t upright_rotation;
};
static_assert(offsetof(Framebuffer, width) == 8);
static_assert(offsetof(Framebuffer, bpp) == 32);
static_assert(offsetof(Framebuffer, edid_size) == 48);
static_assert(sizeof(Framebuffer) == 88);
struct MemoryMapEntry { uint64_t base, length, type; };
struct MemoryMapResponse { uint64_t revision, count; MemoryMapEntry **entries; };
struct MemoryMapRequest { uint64_t id[4]; uint64_t revision; MemoryMapResponse *response; };

__attribute__((used,section(".limine_requests_start"))) volatile uint64_t request_start[4] = {start_id[0],start_id[1],start_id[2],start_id[3]};
__attribute__((used,section(".limine_requests"))) volatile uint64_t base_revision[3] = {base_id[0],base_id[1],3};
__attribute__((used,section(".limine_requests"))) volatile FramebufferRequest framebuffer_request = {{0xc7b1dd30df4c8b88ULL,0x0a82e883a194f07bULL,fb_id[0],fb_id[1]},0,nullptr};
__attribute__((used,section(".limine_requests"))) volatile MemoryMapRequest memmap_request = {{0xc7b1dd30df4c8b88ULL,0x0a82e883a194f07bULL,mm_id[0],mm_id[1]},0,nullptr};
__attribute__((used,section(".limine_requests_end"))) volatile uint64_t request_end[2] = {end_id[0],end_id[1]};

inline void outb(uint16_t port,uint8_t value){ asm volatile("outb %0, %w1"::"a"(value),"Nd"(port)); }
void serial_init(){
 outb(0x3f9,0); outb(0x3fb,0x80); outb(0x3f8,3); outb(0x3f9,0);
 outb(0x3fb,3); outb(0x3fa,0xc7); outb(0x3fc,0x0b);
}
void putc(char c){
 for(uint32_t i=0;i<1000000;++i){ uint8_t s; asm volatile("inb %w1,%0":"=a"(s):"Nd"(0x3fd)); if(s&0x20){outb(0x3f8,(uint8_t)c);return;} }
}
void write(const char *s){ while(*s){if(*s=='\n')putc('\r');putc(*s++);} }
void hex(uint64_t v){
 static constexpr char d[]="0123456789ABCDEF"; write("0x"); bool begun=false;
 for(int shift=60;shift>=0;shift-=4){uint8_t n=(v>>shift)&15;if(n||begun||shift==0){putc(d[n]);begun=true;}}
}
void clear_framebuffer(Framebuffer *fb){
 if(!fb||!fb->address||fb->memory_model!=1||fb->bpp!=32||!fb->width||!fb->height||fb->pitch<fb->width*4)return;
 auto *p=static_cast<volatile uint32_t*>(fb->address); uint64_t stride=fb->pitch/4;
 for(uint64_t y=0;y<fb->height;++y)for(uint64_t x=0;x<fb->width;++x)p[y*stride+x]=0x00101828;
}
[[noreturn]] void halt(){for(;;)asm volatile("cli; hlt");}
}

extern "C" [[noreturn]] void kmain(){
 serial_init(); write("\nDarwinOS custom kernel\n"); write("DARWINOS_KERNEL_ENTRY\n");
 if(base_revision[2] != 0){write("ERROR: Limine base revision rejected\n");halt();}
 write("Limine protocol: ready\n");
 auto *f=framebuffer_request.response;
 if(f&&f->count&&f->framebuffers&&f->framebuffers[0]){auto *fb=f->framebuffers[0];clear_framebuffer(fb);write("Framebuffer ");hex(fb->width);write(" x ");hex(fb->height);write(" pitch ");hex(fb->pitch);write(" bpp ");hex(fb->bpp);write(" model ");hex(fb->memory_model);write("\n");}
 else write("Framebuffer unavailable\n");
 auto *m=memmap_request.response;
 if(m){write("Memory map entries ");hex(m->count);write("\n");for(uint64_t i=0;i<m->count;++i){auto *e=m->entries[i];write("base ");hex(e->base);write(" length ");hex(e->length);write(" type ");hex(e->type);write("\n");}}
 else write("Memory map unavailable\n");
 write("DARWINOS_KERNEL_READY\n"); halt();
}
