#include "basic_include.h"
#include "hal/spi_nor.h"

#if ERRLOG_ENABLE

#include "lib/atcmd/libatcmd.h"
#include "lib/common/atcmd.h"
#include "lib/ota/fw.h"
#include "lib/ota/fwinfo.h"
#include "syscfg.h"

#define SYS_ERRLOG_MAGIC   0x1234
#define ERRLOG_LEVEL       6
#define ERRLOG_FLUSH_FULL  BIT(0)
#define ERRLOG_FLUSH_FORCE BIT(1)

struct sys_errlog_hdr {
    uint16 magic;
    uint8  sn;
    uint8  rev;
};

struct sys_errlog {
    struct os_work work;
    struct os_mutex lock;
    uint8 *buf[2];
    uint16 used[2];
    uint16 buf_size;
    uint8 level;
    uint8 cur_buf;
    uint8 request;
};

__bobj static struct sys_errlog _errlogs;

static void sys_errlog_schedule_flush(uint8 request);

static uint16 sys_errlog_capacity(void)
{
    return _errlogs.buf_size - sizeof(struct sys_errlog_hdr) - 1;
}

__weak int32 errlog_flashinfo(struct spi_nor_flash **flash, uint32 *addr, uint32 *size)
{
    return RET_ERR;
}

static int32 sys_errlog_layout(uint16 buf_size, struct spi_nor_flash **flash,
                               uint32 *addr, uint32 *size)
{
    if (buf_size <= sizeof(struct sys_errlog_hdr) + 1 ||
        errlog_flashinfo(flash, addr, size) != RET_OK ||
        !*flash || !(*flash)->sector_size || (*flash)->sector_size % buf_size ||
        *addr % (*flash)->sector_size || *size % (*flash)->sector_size ||
        *addr >= (*flash)->size || *size > (*flash)->size - *addr ||
        !*size || *size / buf_size >= 128) {
        return RET_ERR;
    }
    return RET_OK;
}

static uint8 sys_errlog_fw_overlaps(struct spi_nor_flash *flash, uint32 base,
                                    uint32 addr, uint32 size)
{
    struct fwinfo_spiflash_header_boot boot;

    if (base >= addr + size) {
        return 0;
    }
    spi_nor_read(flash, base, (uint8 *)&boot, sizeof(boot));
    if (boot.boot_flag == 0 || boot.boot_flag == 0xffff) {
        return 0;
    }
    if (boot.boot_flag != FWINFO_BOOT_HDR ||
        fwinfo_crc16((uint8 *)&boot, sizeof(boot) - sizeof(boot.head_crc16)) != boot.head_crc16) {
        return 1;
    }

    /* Use the same image extent as fwinfo_get_fw_lenght(). */
    return base >= addr || boot.boot_code_offset_addr > addr - base ||
           boot.boot_from_flash_len > addr - base - boot.boot_code_offset_addr;
}

static int32 sys_errlog_open(struct spi_nor_flash *flash, uint32 addr, uint32 size)
{
    struct ota_fwinfo ota;
    int32 ret = spi_nor_open(flash);

    if (ret != RET_OK) {
        return ret;
    }

    /* OTA sets this flag before accessing flash and clears it after committing. */
    if (sys_status.upgrading) {
        ret = -EBUSY;
    } else if (ota_fwinfo_get(&ota) != RET_OK) {
        ret = RET_ERR;
    } else if ((flash == ota.flash0 && sys_errlog_fw_overlaps(flash, ota.addr0, addr, size)) ||
               (flash == ota.flash1 && sys_errlog_fw_overlaps(flash, ota.addr1, addr, size))) {
        ret = -ENOSPC;
    }
    if (ret != RET_OK) {
        spi_nor_close(flash);
    }
    return ret;
}

static void sys_errlog_find_next(struct spi_nor_flash *flash, uint32 addr,
                                 uint32 size, uint32 *next, uint8 *sn)
{
    uint32 off;
    uint8 found = 0;
    struct sys_errlog_hdr hdr;

    *next = 0;
    *sn = 0;
    for (off = 0; off < size; off += _errlogs.buf_size) {
        spi_nor_read(flash, addr + off, (uint8 *)&hdr, sizeof(hdr));
        /* The ring holds fewer than half the sequence numbers. */
        if (hdr.magic == SYS_ERRLOG_MAGIC &&
            (!found || (int8)(hdr.sn - *sn) > 0)) {
            found = 1;
            *sn = hdr.sn;
            *next = off + _errlogs.buf_size;
        }
    }
    if (*next == size) {
        *next = 0;
    }
}

static uint8 sys_errlog_slot_erased(struct spi_nor_flash *flash, uint32 addr)
{
    struct sys_errlog_hdr hdr;

    spi_nor_read(flash, addr, (uint8 *)&hdr, sizeof(hdr));
    return hdr.magic == 0xffff && hdr.sn == 0xff && hdr.rev == 0xff;
}

static int32 sys_errlog_write(struct spi_nor_flash *flash, uint32 addr, uint8 sn)
{
    uint32 flags = disable_irq();
    uint8 buf_idx = !_errlogs.cur_buf;
    uint16 len = _errlogs.used[buf_idx];
    struct sys_errlog_hdr *hdr = (struct sys_errlog_hdr *)_errlogs.buf[buf_idx];
    struct sys_errlog_hdr written = { .rev = 0xff };
    uint8 *payload = (uint8 *)(hdr + 1);
    uint8 verify[64];
    uint16 off, chunk, i;
    uint32 payload_addr = addr + sizeof(*hdr);
    uint32 rev_addr = addr + offsetof(struct sys_errlog_hdr, rev);

    enable_irq(flags);
    if (!len) {
        return RET_OK;
    }

    /* A nonempty inactive buffer belongs to the writer until used is reset. */
    if (addr % flash->sector_size == 0) {
        spi_nor_sector_erase(flash, addr);
    }
    if (!sys_errlog_slot_erased(flash, addr)) {
        return RET_ERR;
    }
    hdr->magic = SYS_ERRLOG_MAGIC;
    hdr->sn = sn;
    hdr->rev = 0;
    payload[len++] = '\0';
    /* Mark an interrupted write before programming data, then commit the magic. */
    spi_nor_write(flash, rev_addr, &hdr->rev, 1);
    spi_nor_read(flash, rev_addr, &written.rev, 1);
    if (written.rev != hdr->rev) {
        return RET_ERR;
    }
    spi_nor_write(flash, payload_addr, payload, len);
    for (off = 0; off < len; off += chunk) {
        chunk = len - off;
        if (chunk > sizeof(verify)) {
            chunk = sizeof(verify);
        }
        /* The read API has no status. Detect bytes it leaves untouched. */
        for (i = 0; i < chunk; i++) {
            verify[i] = (uint8)~payload[off + i];
        }
        spi_nor_read(flash, payload_addr + off, verify, chunk);
        if (os_memcmp(verify, payload + off, chunk)) {
            return RET_ERR;
        }
    }
    spi_nor_write(flash, addr, (uint8 *)hdr, offsetof(struct sys_errlog_hdr, rev));
    spi_nor_read(flash, addr, (uint8 *)&written, sizeof(written));
    if (written.magic != hdr->magic || written.sn != hdr->sn) {
        return RET_ERR;
    }

    flags = disable_irq();
    _errlogs.used[buf_idx] = 0;
    enable_irq(flags);
    return RET_OK;
}

static int32 sys_errlog_flush_buffers(uint8 force)
{
    struct spi_nor_flash *flash;
    uint32 addr, size, next, flags;
    uint16 used;
    uint8 sn, ready;
    int32 ret = RET_ERR;

    if (!_errlogs.buf_size ||
        os_mutex_lock(&_errlogs.lock, osWaitForever) != RET_OK) {
        return RET_ERR;
    }

    flags = disable_irq();
    ready = _errlogs.used[!_errlogs.cur_buf] != 0;
    used = _errlogs.used[_errlogs.cur_buf];
    if (!ready && ((used == sys_errlog_capacity()) || (force && used))) {
        _errlogs.cur_buf = !_errlogs.cur_buf;
        ready = 1;
        force = 0;
    }
    enable_irq(flags);

    if (!ready) {
        ret = RET_OK;
    } else if (sys_errlog_layout(_errlogs.buf_size, &flash, &addr, &size) == RET_OK &&
               (ret = sys_errlog_open(flash, addr, size)) == RET_OK) {
        sys_errlog_find_next(flash, addr, size, &next, &sn);
        if (next % flash->sector_size && !sys_errlog_slot_erased(flash, addr + next)) {
            next = (next - next % flash->sector_size + flash->sector_size) % size;
        }
        ret = sys_errlog_write(flash, addr + next, ++sn);
        if (ret == RET_OK && force) {
            flags = disable_irq();
            if (!_errlogs.used[!_errlogs.cur_buf]) {
                _errlogs.cur_buf = !_errlogs.cur_buf;
            }
            enable_irq(flags);

            next = (next + _errlogs.buf_size) % size;
            ret = sys_errlog_write(flash, addr + next, ++sn);
        }
        spi_nor_close(flash);
    }
    if (ret == -ENOSPC) {
        _errlogs.level = 0;
    }
    /* The active buffer may have filled while the previous one was busy. */
    flags = disable_irq();
    ready = (_errlogs.used[!_errlogs.cur_buf] != 0) ||
            (_errlogs.used[_errlogs.cur_buf] == sys_errlog_capacity());
    enable_irq(flags);
    os_mutex_unlock(&_errlogs.lock);
    if ((ret == RET_OK) && ready) {
        sys_errlog_schedule_flush(ERRLOG_FLUSH_FULL);
    }
    return ret;
}

void sys_errlog_flush(uint32 p1, uint32 p2, uint32 p3)
{
    int32 ret = sys_errlog_flush_buffers(p1 == 0xffffffff);

    if (ret == -ENOSPC) {
        hgprintf_out("ERRLOG FLUSH: area occupied by firmware\r\n", 0);
    } else if (ret != RET_OK && ret != -EBUSY) {
        hgprintf_out("ERRLOG FLUSH: write failed\r\n", 0);
    }
}

static int32 sys_errlog_flush_work(struct os_work *work)
{
    uint32 flags = disable_irq();
    uint8 request = _errlogs.request;

    _errlogs.request = 0;
    enable_irq(flags);

    if (request) {
        sys_errlog_flush(request & ERRLOG_FLUSH_FORCE ? 0xffffffff : 0, 0, 0);
    }
    return RET_OK;
}

static void sys_errlog_schedule_flush(uint8 request)
{
    uint32 flags = disable_irq();
    uint8 pending = _errlogs.request;
    int32 ret = RET_OK;

    _errlogs.request |= request;
    if (!pending) {
        ret = os_run_work(&_errlogs.work);
        if (ret != RET_OK) {
            _errlogs.request = 0;
        }
    }
    enable_irq(flags);
    if (ret != RET_OK) {
        hgprintf_out("ERRLOG FLUSH: work queue unavailable\r\n", 0);
    }
}

void errlog_flush(void)
{
    if (_errlogs.level && !sys_status.upgrading) {
        sys_errlog_schedule_flush(ERRLOG_FLUSH_FORCE);
    }
}

void sys_errlog_save(char *log, int32 len, uint8 level)
{
    uint32 flags;
    uint16 capacity;
    uint8 buf_idx;
    uint8 ready;

    if (log == NULL || !level || !_errlogs.level ||
        level > _errlogs.level || sys_status.upgrading) {
        return;
    }
    if (!len) {
        len = os_strlen(log);
    }
    capacity = sys_errlog_capacity();
    if (len <= 0 || len > capacity) {
        return;
    }

    flags = disable_irq();
    buf_idx = _errlogs.cur_buf;
    if (_errlogs.used[buf_idx] + len > capacity && !_errlogs.used[!buf_idx]) {
        buf_idx = !buf_idx;
        _errlogs.cur_buf = buf_idx;
    }
    if (_errlogs.used[buf_idx] + len <= capacity) {
        memcpy(_errlogs.buf[buf_idx] + sizeof(struct sys_errlog_hdr) +
               _errlogs.used[buf_idx], log, len);
        _errlogs.used[buf_idx] += len;
        if (_errlogs.used[buf_idx] == capacity && !_errlogs.used[!buf_idx]) {
            _errlogs.cur_buf = !buf_idx;
        }
    }
    ready = _errlogs.used[!_errlogs.cur_buf] != 0;
    enable_irq(flags);

    if (ready) {
        sys_errlog_schedule_flush(ERRLOG_FLUSH_FULL);
    }
}

void sys_errlog_init(int8 level, uint16 buf_size)
{
    struct spi_nor_flash *flash;
    uint32 addr, size;
    uint8 *buf1, *buf2;

    if (!_errlogs.buf_size && buf_size) {
        if (sys_errlog_layout(buf_size, &flash, &addr, &size) != RET_OK) {
            hgprintf_out("ERRLOG INIT: invalid flash layout\r\n", 0);
            return;
        }
        buf1 = os_malloc(buf_size);
        buf2 = os_malloc(buf_size);
        if (!buf1 || !buf2 || os_mutex_init(&_errlogs.lock) != RET_OK) {
            if (buf1) os_free(buf1);
            if (buf2) os_free(buf2);
            hgprintf_out("ERRLOG INIT: resource allocation failed\r\n", 0);
            return;
        }
        OS_WORK_INIT(&_errlogs.work, sys_errlog_flush_work, 0);
        _errlogs.buf[0] = buf1;
        _errlogs.buf[1] = buf2;
        _errlogs.buf_size = buf_size;
    }
    if (_errlogs.buf_size) {
        _errlogs.level = level;
    }
}

static int32 sys_errlog_dump_flash(void)
{
    struct spi_nor_flash *flash;
    uint32 addr, size, next, off, end, len;
    uint8 sn;
    struct sys_errlog_hdr *hdr;
    char *log;
    int32 ret = RET_ERR;

    if (sys_errlog_layout(_errlogs.buf_size, &flash, &addr, &size) != RET_OK) {
        return RET_ERR;
    }
    hdr = os_malloc(_errlogs.buf_size);
    if (!hdr) {
        return RET_ERR;
    }
    if (os_mutex_lock(&_errlogs.lock, osWaitForever) != RET_OK) {
        os_free(hdr);
        return RET_ERR;
    }
    ret = sys_errlog_open(flash, addr, size);
    if (ret == RET_OK) {
        sys_errlog_find_next(flash, addr, size, &next, &sn);
        spi_nor_close(flash);

        log = (char *)(hdr + 1);
        end = _errlogs.buf_size - sizeof(*hdr);
        for (off = 0; off < size; off += _errlogs.buf_size) {
            ret = sys_errlog_open(flash, addr, size);
            if (ret != RET_OK) {
                break;
            }
            spi_nor_read(flash, addr + (next + off) % size,
                         (uint8 *)hdr, _errlogs.buf_size);
            spi_nor_close(flash);
            if (hdr->magic != SYS_ERRLOG_MAGIC ||
                (uint8)(sn - hdr->sn) >= size / _errlogs.buf_size) {
                continue;
            }
            /* Old records may end with unwritten flash instead of NUL. */
            for (len = 0; len < end && log[len] && (uint8)log[len] != 0xff; len++) {
            }
            if (len) {
                hgprintf_out(log, len);
            }
        }
    }
    os_mutex_unlock(&_errlogs.lock);
    os_free(hdr);
    return ret;
}

void sys_errlog_dump(void)
{
    if (sys_errlog_dump_flash() != RET_OK) {
        hgprintf_out("ERRLOG DUMP: read failed\r\n", 0);
    }
}

static int32 sys_errlog_clear(void)
{
    struct spi_nor_flash *flash;
    uint32 addr, size, off, slot, flags;
    int32 ret;

    if (sys_errlog_layout(_errlogs.buf_size, &flash, &addr, &size) != RET_OK ||
        os_mutex_lock(&_errlogs.lock, osWaitForever) != RET_OK) {
        return RET_ERR;
    }
    ret = sys_errlog_open(flash, addr, size);
    if (ret == RET_OK) {
        for (off = 0; off < size; off += flash->sector_size) {
            spi_nor_sector_erase(flash, addr + off);
        }
        for (slot = 0; slot < size; slot += _errlogs.buf_size) {
            if (!sys_errlog_slot_erased(flash, addr + slot)) {
                ret = RET_ERR;
                break;
            }
        }
        if (ret == RET_OK) {
            flags = disable_irq();
            _errlogs.used[0] = 0;
            _errlogs.used[1] = 0;
            enable_irq(flags);
        }
        spi_nor_close(flash);
    }
    os_mutex_unlock(&_errlogs.lock);
    return ret;
}

int32 sys_atcmd_errlog(const char *cmd, char *argv[], uint32 argc)
{
    int32 ret = RET_OK;

    if (!_errlogs.buf_size || argc != 1 || argv[0][0] < '0' ||
        argv[0][0] > '4' || argv[0][1]) {
        atcmd_error;
        return 0;
    }

    switch (argv[0][0]) {
        case '0':
            sys_errlog_init(0, 0);
            break;
        case '1': {
            struct spi_nor_flash *flash;
            uint32 addr, size;

            ret = sys_errlog_layout(_errlogs.buf_size, &flash, &addr, &size);
            if (ret == RET_OK) {
                ret = sys_errlog_open(flash, addr, size);
                if (ret == RET_OK) {
                    spi_nor_close(flash);
                    sys_errlog_init(ERRLOG_LEVEL, 0);
                }
            }
            break;
        }
        case '2':
            if (_errlogs.level) {
                ret = sys_errlog_flush_buffers(1);
            }
            break;
        case '3':
            hgprintf_out("ERRLOG DUMP:\r\n", 0);
            ret = sys_errlog_dump_flash();
            break;
        case '4':
            ret = sys_errlog_clear();
            if (ret == RET_OK) {
                hgprintf_out("ERRLOG CLEAN\r\n", 0);
            }
            break;
    }
    if (ret == RET_OK) {
        atcmd_ok;
    } else {
        atcmd_error;
    }
    return 0;
}
#else
void errlog_flush(void){}
void sys_errlog_save(char *log, int32 len, uint8 level){}
void sys_errlog_flush(uint32 p1, uint32 p2, uint32 p3){}
void sys_errlog_init(int8 level, uint16 buf_size){}
void sys_errlog_dump(void){}
#endif

