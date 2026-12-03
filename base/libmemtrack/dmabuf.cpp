#include <fstream>
#include <sstream>
#include <regex>
#include <vector>
#include <algorithm>
#include <unistd.h>
#include <fcntl.h>

#include <cerrno>
#include <sys/stat.h>
#include <sys/ioctl.h>

#include <hardware/memtrack.h>
#include <hardware/exynos/ion.h>

#include "memtrack_exynos.h"
#include "TraceMemory.h"
#include <unordered_set>
#include <unordered_map>

using namespace std;

#define NUM_AVAILABLE_FLAGS 4U
static const uint32_t available_flags [NUM_AVAILABLE_FLAGS] = {
    MEMTRACK_FLAG_SMAPS_UNACCOUNTED | MEMTRACK_FLAG_SHARED_PSS | MEMTRACK_FLAG_SYSTEM | MEMTRACK_FLAG_NONSECURE,
    MEMTRACK_FLAG_SMAPS_UNACCOUNTED | MEMTRACK_FLAG_SHARED_PSS | MEMTRACK_FLAG_DEDICATED | MEMTRACK_FLAG_NONSECURE,
    MEMTRACK_FLAG_SMAPS_UNACCOUNTED | MEMTRACK_FLAG_SHARED_PSS | MEMTRACK_FLAG_SYSTEM | MEMTRACK_FLAG_SECURE,
    MEMTRACK_FLAG_SMAPS_UNACCOUNTED | MEMTRACK_FLAG_SHARED_PSS | MEMTRACK_FLAG_DEDICATED | MEMTRACK_FLAG_SECURE,
};

struct DmabufBuffer {
    unsigned int id;
    unsigned int type;
    size_t size;
    size_t pss;
    DmabufBuffer(unsigned int _id, size_t _size, size_t _pss)
        : id(_id), type(MEMTRACK_FLAG_SMAPS_UNACCOUNTED | MEMTRACK_FLAG_SHARED_PSS), size(_size), pss(_pss)
    { }
    void setFlags(unsigned int flags) { type |= (flags & ION_FLAG_PROTECTED) ? MEMTRACK_FLAG_SECURE : MEMTRACK_FLAG_NONSECURE; }
    void setPoolType(string _type) { type |= (_type == "carveout") ? MEMTRACK_FLAG_DEDICATED : MEMTRACK_FLAG_SYSTEM; }
};

const char ION_BUFFERS_PATH[] = "/sys/kernel/debug/ion/buffers";

static bool is_gki_dmabuf_footprint(void)
{
    ifstream ion(ION_BUFFERS_PATH);
    if (!ion)
        return true;

    return false;
}

static int dmabuf_gki_footprint(struct memtrack_record *records, pid_t pid, int type, int count)
{
    uint32_t sizes[NUM_AVAILABLE_FLAGS] = {};
    int ret = exynos_memtrack::queryTrace(pid, static_cast<uint32_t>(type), count,
                                         available_flags, sizes);
    if (ret) return ret;
    for (int i = 0; i < count; ++i) records[i].size_in_bytes = sizes[i];
    return 0;
}

const char DMABUF_FOOTPRINT_PATH[] = "/sys/kernel/debug/dma_buf/footprint/";

static int dmabuf_footprint(vector<DmabufBuffer> &buffers, pid_t pid, int type)
{
    ostringstream dmabuf_path;
    dmabuf_path << DMABUF_FOOTPRINT_PATH << pid;

    ifstream dmabuf(dmabuf_path.str());
    if (!dmabuf)
        return -ENODEV;

    //
    // exp_name      size     share
    // ion-102   69271552  34635776
    regex rex("\\s*ion-(\\d+)\\s+(\\d+)\\s+(\\d+)(?:\\s.*)?");
    smatch mch;
    // 1-id, 2-size, 3-pss
    unordered_map<unsigned int, size_t> ids;
    char line[1024];
    size_t rows = 0;
    while (dmabuf.getline(line, sizeof(line))) {
        if (++rows > 32768) return -E2BIG;
        if (dmabuf.eof()) return -EIO;
        const string row(line);
        if (!regex_match(row, mch, rex)) {
            if (row.find("ion-") != string::npos) return -EIO;
            continue;
        }
        uint64_t id, size, pss;
        auto parse = [&](size_t field, uint64_t max, uint64_t *out) {
            const string text = mch[field].str();
            return exynos_memtrack::parseUnsigned(text.data(), text.size(), 10, max, out);
        };
        if (buffers.size() >= 16384 || !parse(1, UINT32_MAX, &id) ||
            !parse(2, SIZE_MAX, &size) || !parse(3, size, &pss) || !size ||
            !ids.emplace(static_cast<unsigned int>(id), buffers.size()).second) return -EIO;
        buffers.emplace_back(id, size, pss);
    }
    if (!dmabuf.eof() || dmabuf.bad()) return -EIO;

    if (buffers.size() == 0)
        return 0;

    ifstream ion(ION_BUFFERS_PATH);
    if (!ion)
        return -ENODEV;

    // [  id]            heap heaptype flags size(kb) : iommu_mapped...
    // [ 106] ion_system_heap   system  0x40    16912 : 19080000.dsim(0)
    regex rexion("\\[ *(\\d+)\\] +[[:alnum:]\\-_]+ +(\\w+) +([x[:xdigit:]]+) +(\\d+)(?:\\s.*)?");
    // 1-id, 2-heaptype, 3-flags, 4-size
    unordered_set<unsigned int> matched;
    rows = 0;
    while (ion.getline(line, sizeof(line))) {
        if (++rows > 131072) return -E2BIG;
        if (ion.eof()) return -EIO;
        const string row(line);
        if (regex_match(row, mch, rexion)) {
            uint64_t id, flags, kb;
            auto parse = [&](size_t field, unsigned base, uint64_t max, uint64_t *out) {
                const string text = mch[field].str();
                return exynos_memtrack::parseUnsigned(text.data(), text.size(), base, max, out);
            };
            if (!parse(1, 10, UINT32_MAX, &id) || !parse(3, 16, UINT32_MAX, &flags) ||
                !parse(4, 10, SIZE_MAX / 1024, &kb)) return -EIO;
            const size_t len = static_cast<size_t>(kb * 1024);
            const auto found = ids.find(static_cast<unsigned int>(id));
            auto elem = found == ids.end() ? end(buffers) : begin(buffers) + found->second;
            if (elem != end(buffers) && elem->size != len) return -EIO;
            if (elem != end(buffers) && !matched.insert(id).second) return -EIO;
            // passes if type = OTHER && not flag & hwrender or type == GRAPHIC && flag & hwrender
            if ((elem != end(buffers)) && ((type == MEMTRACK_TYPE_OTHER) == !(flags & ION_FLAG_MAY_HWRENDER))) {
                elem->setFlags(flags);
                elem->setPoolType(mch[2]);
            }
        }
    }

    if (!ion.eof() || ion.bad() || matched.size() != buffers.size()) return -EIO;
    return 0;
}

int dmabuf_memtrack_get_memory(pid_t pid, int type, struct memtrack_record *records, size_t *num_records)
{
    int ret;
    if (!num_records || pid < 0 || (*num_records && !records)) return -EINVAL;

    if ((type != MEMTRACK_TYPE_OTHER) && (type != MEMTRACK_TYPE_GRAPHICS))
        return -ENODEV;

    if (*num_records == 0) {
        *num_records = NUM_AVAILABLE_FLAGS;
        return 0;
    }

    *num_records = (*num_records < NUM_AVAILABLE_FLAGS) ? *num_records : NUM_AVAILABLE_FLAGS;

    for (size_t i = 0; i < *num_records; i++) {
        records[i].size_in_bytes = 0;
        records[i].flags = available_flags[i];
    }

    if (is_gki_dmabuf_footprint())
        return dmabuf_gki_footprint(records, pid, type, *num_records);

    vector<DmabufBuffer> buffers;
    ret = dmabuf_footprint(buffers, pid, type);
    if (ret)
	    return ret;

    size_t totals[NUM_AVAILABLE_FLAGS] = {};
    for (const auto &item: buffers) {
        for (size_t i = 0; i < *num_records; i++) {
            if (item.type == available_flags[i]) {
                if (item.pss > SIZE_MAX - totals[i]) return -EOVERFLOW;
                totals[i] += item.pss;
                break;
            }
        }
    }

    for (size_t i = 0; i < *num_records; ++i) records[i].size_in_bytes = totals[i];
    return 0;
}
