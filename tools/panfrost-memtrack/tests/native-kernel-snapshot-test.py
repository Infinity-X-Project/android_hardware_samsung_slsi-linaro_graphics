#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Execute the actual snapshot function with a minimal host lock/backing model.

This checks branch behavior and complete unwind, not kernel concurrency or ABI
compilation. The kernel build and lockdep tests remain mandatory.
"""
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(sys.argv[1])
source = (root / 'drivers/gpu/drm/panfrost/panfrost_gem.c').read_text()
start = source.index('int panfrost_gem_native_snapshot(')
end = source.index('\n/* Versioned diagnostic records.', start)
fn = source[start:end]
stub = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
typedef uint64_t u64;
#define PANFROST_MEMTRACK_MAX_OBJECTS 16
#define PAGE_SHIFT 12
#define PAGE_ALIGNED(x) (((x) & 4095) == 0)
#define ARRAY_SIZE(x) (sizeof(x) / sizeof((x)[0]))
#define READ_ONCE(x) (x)
#define check_add_overflow(a,b,out) __builtin_add_overflow(a,b,out)
struct mutex { int locked, busy; };
struct dma_resv { int locked, busy; };
struct kref { unsigned int value; };
struct refcount { unsigned int value; };
struct mapping { unsigned long nrpages; };
struct file { struct mapping *f_mapping; };
struct drm_gem_object {
    struct dma_resv _resv, *resv;
    struct kref refcount;
    struct file *filp;
    size_t size;
};
struct shmem {
    struct drm_gem_object base;
    void *pages;
    struct refcount pages_use_count;
};
struct panfrost_gem_object {
    struct shmem base;
    struct panfrost_gem_object *inventory_node;
    bool inventory_imported, is_heap, mmu_quarantined;
    unsigned long accounting_flags;
};
struct panfrost_device {
    struct mutex gems_lock;
    struct panfrost_gem_object *gems_list;
};
#define list_for_each_entry(bo,head,member) \
    for ((bo)=*(head); (bo); (bo)=(bo)->member)
static int held;
static bool mutex_trylock(struct mutex *m) {
    assert(!m->locked); if (m->busy) return false; m->locked=1; return true;
}
static void mutex_unlock(struct mutex *m) { assert(m->locked && !held); m->locked=0; }
static unsigned int kref_read(struct kref *r) { return r->value; }
static unsigned int refcount_read(struct refcount *r) { return r->value; }
static bool dma_resv_trylock(struct dma_resv *r) {
    assert(!r->locked); if (r->busy) return false; r->locked=1; ++held; return true;
}
static void dma_resv_unlock(struct dma_resv *r) { assert(r->locked && held); r->locked=0; --held; }
'''
tests = r'''
#define N 1025
static struct panfrost_gem_object bo[N];
static struct file file[N];
static struct mapping mapping[N];
static struct panfrost_device dev;
static void setup(unsigned int n) {
    memset(bo,0,sizeof(bo)); memset(&dev,0,sizeof(dev));
    assert(held == 0 && n <= N);
    if (n) dev.gems_list = bo;
    for (unsigned int i=0;i<n;i++) {
        struct drm_gem_object *obj = &bo[i].base.base;
        bo[i].inventory_node = i+1<n ? &bo[i+1] : NULL;
        obj->resv = &obj->_resv; obj->refcount.value=1;
        obj->size=8192; obj->filp=&file[i];
        file[i].f_mapping=&mapping[i]; mapping[i].nrpages=2;
        bo[i].base.pages=&bo[i]; bo[i].base.pages_use_count.value=1;
    }
}
static void check(int wanted, u64 wanted_bytes, unsigned int wanted_count) {
    u64 bytes=123; unsigned int count=123;
    assert(panfrost_gem_native_snapshot(&dev,&bytes,&count)==wanted);
    if (wanted) assert(bytes==123 && count==123);
    else assert(bytes==wanted_bytes && count==wanted_count);
    assert(!held && !dev.gems_lock.locked);
    for (unsigned int i=0;i<N;i++) assert(!bo[i].base.base._resv.locked);
}
int main(void) {
    setup(0); check(0,0,0);
    setup(2); check(0,16384,2);
    bo[1].inventory_imported=true; check(0,8192,1);
    setup(2); bo[1].base.base._resv.busy=1; check(-EAGAIN,0,0);
    setup(2); dev.gems_lock.busy=1; check(-EAGAIN,0,0);
    setup(2); bo[1].base.base.refcount.value=0; check(-EAGAIN,0,0);
    setup(2); bo[1].base.base.resv=&bo[0].base.base._resv; check(-EOPNOTSUPP,0,0);
    setup(2); bo[1].accounting_flags=1; check(-EOPNOTSUPP,0,0);
    setup(2); bo[1].accounting_flags=2; check(-EOPNOTSUPP,0,0);
    setup(2); bo[1].is_heap=true; check(-EOPNOTSUPP,0,0);
    setup(2); bo[1].mmu_quarantined=true; check(-EOPNOTSUPP,0,0);
    setup(2); bo[1].base.base.filp=NULL; check(-EOPNOTSUPP,0,0);
    setup(2); bo[1].base.base.size=0; check(-EOPNOTSUPP,0,0);
    setup(2); bo[1].base.base.size=8193; check(-EOPNOTSUPP,0,0);
    setup(2); bo[1].base.pages=NULL; check(-EOPNOTSUPP,0,0);
    setup(2); bo[1].base.pages_use_count.value=0; check(-EOPNOTSUPP,0,0);
    setup(2); mapping[1].nrpages=1; check(-EOPNOTSUPP,0,0);
    setup(17); check(-E2BIG,0,0);
    setup(N); for (unsigned int i=0;i<N;i++) bo[i].inventory_imported=true;
    check(-E2BIG,0,0);
    if (sizeof(size_t)==8) {
        setup(2); bo[1].base.base.size=(size_t)(UINT64_MAX & ~4095ULL);
        mapping[1].nrpages=bo[1].base.base.size>>12; check(-EOVERFLOW,0,0);
    }
    puts("Native kernel snapshot branch and unwind model passed");
}
'''
with tempfile.TemporaryDirectory(prefix='panfrost-native-snapshot-test-') as d:
    src = pathlib.Path(d) / 'test.c'
    exe = pathlib.Path(d) / 'test'
    src.write_text(stub + '\n' + fn + '\n' + tests)
    subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', str(src), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
