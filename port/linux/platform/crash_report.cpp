// Crash diagnostics: a fatal signal writes everything needed to place the fault without adb or a
// debugger: the signal and its fault address classified against /proc/self/maps, device and hardware
// details, runtime state, the registers, the stack trace with each address's module and offset, and
// the executable mappings. The report goes straight to port.log on Android (main.c's PortLogDirect,
// async-signal-safe writes) and to stderr and crash.log on the desktop builds, on the thread's alternate
// stack, so a stack overflow or corrupt frame pointer still leaves a report.
//
// Stack traces come from the frame pointer chain (the builds compile with -fno-omit-frame-pointer) plus
// the ARM64 link register for leaf functions; a corrupted chain falls back to scanning the thread's stack for
// executable addresses. Reading another process's memory isn't needed: every address is first checked against
// the readable stack mapping in /proc/self/maps.
//
// The report also names each executable frame from the ELF's .dynsym (Android keeps the native library
// uncompressed in base.apk, and the build exports every function), and dumps the trace ring: the last game
// stage being run and the last events the SA-MP client and game code recorded (PortTraceStage/PortTraceEvent).
#include "platform.h"

#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/sysinfo.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>
#include <ucontext.h>

#if defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

#if defined(__linux__)
#include <cxxabi.h>
#include <elf.h>
#endif

#if defined(__x86_64__) && !defined(__ANDROID__)
#include <sys/ucontext.h>
#endif

#if defined(__ANDROID__)
extern "C" void PortLogDirect(const char *text, int length);
#endif

#if defined(__linux__)

namespace {

const int MAX_EXEC_MAPS = 256;
const int MAX_FRAMES = 64;
const int MAX_SPECIAL = 4;  // pc, lr, sp, fault
const int OUT_SIZE = 4096;
const int PATH_SIZE = 160;

struct MapInfo
{
    bool found;
    uintptr_t start, end;
    uintptr_t offset;
    char perms[5];
    char path[PATH_SIZE];
};

struct ExecMapping
{
    uintptr_t start, end;
    uintptr_t offset;
    char path[PATH_SIZE];
};

ExecMapping execMappings[MAX_EXEC_MAPS];
int execMappingCount;
MapInfo specialMaps[MAX_SPECIAL];

char outBuffer[OUT_SIZE];
int outLength;
volatile sig_atomic_t inCrash;
char versionText[64] = "unknown";
char deviceInfo[8192];
int deviceInfoLength;
char crashLogPath[512];
int crashLogFd = -1;

// ---- trace ring (PortTraceStage / PortTraceEvent) ----
struct TraceEvent
{
    unsigned long long timeNs;
    int tid;
    char tag[24];
    char text[112];
};
const int TRACE_EVENT_MAX = 256;
TraceEvent traceEvents[TRACE_EVENT_MAX];
volatile unsigned traceTotal;
char traceStage[80];
unsigned long long traceStageStartNs;
volatile int traceStageTid;

void CopyText(char *dst, int cap, const char *src)
{
    int i = 0;
    if (!src)
        src = "";
    while (src[i] && i < cap - 1)
    {
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
}

const char *PathText(const char *path)
{
    return path && path[0] ? path : "[anon]";
}

void WriteFd(int fd, const char *text, int length)
{
    int offset = 0;
    while (offset < length)
    {
        ssize_t written = write(fd, text + offset, (size_t)(length - offset));
        if (written <= 0)
            break;
        offset += (int)written;
    }
}

void WriteRaw(const char *text, int length)
{
    if (length <= 0)
        return;
#if defined(__ANDROID__)
    PortLogDirect(text, length);
#else
    if (crashLogFd < 0)
    {
        const char *path = crashLogPath[0] ? crashLogPath : "crash.log";
        crashLogFd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0644);
    }
    if (crashLogFd >= 0)
    {
        WriteFd(crashLogFd, text, length);
        fsync(crashLogFd);
    }
    WriteFd(2, text, length);
#endif
}

void DeviceAppend(const char *text, int length)
{
    if (length <= 0 || deviceInfoLength >= (int)sizeof(deviceInfo) - 1)
        return;
    int room = (int)sizeof(deviceInfo) - 1 - deviceInfoLength;
    int take = length < room ? length : room;
    memcpy(deviceInfo + deviceInfoLength, text, (size_t)take);
    deviceInfoLength += take;
    deviceInfo[deviceInfoLength] = 0;
}

void DevicePrintf(const char *format, ...)
{
    char text[512];
    va_list args;
    va_start(args, format);
    int length = vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    if (length < 0)
        return;
    if (length >= (int)sizeof(text))
        length = (int)sizeof(text) - 1;
    DeviceAppend(text, length);
}

void DeviceFile(const char *path, const char *label, int maxBytes)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return;
    DevicePrintf("--- %s ---\n", label);
    char buffer[512];
    int remaining = maxBytes;
    while (remaining > 0)
    {
        int want = remaining < (int)sizeof(buffer) ? remaining : (int)sizeof(buffer);
        ssize_t got = read(fd, buffer, (size_t)want);
        if (got <= 0)
            break;
        DeviceAppend(buffer, (int)got);
        remaining -= (int)got;
    }
    close(fd);
    if (deviceInfoLength > 0 && deviceInfo[deviceInfoLength - 1] != '\n')
        DeviceAppend("\n", 1);
}

#if defined(__ANDROID__)
void DeviceProperty(const char *name)
{
    char value[PROP_VALUE_MAX];
    value[0] = 0;
    int length = __system_property_get(name, value);
    if (length > 0)
        DevicePrintf("%s: %s\n", name, value);
    else
        DevicePrintf("%s: (not set)\n", name);
}
#endif

void CollectDeviceInfo()
{
    deviceInfoLength = 0;
    deviceInfo[0] = 0;
    struct utsname uts;
    if (uname(&uts) == 0)
        DevicePrintf("kernel: %s %s %s %s\n", uts.sysname, uts.release, uts.version, uts.machine);
    long cores = sysconf(_SC_NPROCESSORS_CONF);
    long online = sysconf(_SC_NPROCESSORS_ONLN);
    DevicePrintf("cpu: %ld configured, %ld online\n", cores, online);
    struct sysinfo memory;
    if (sysinfo(&memory) == 0)
    {
        unsigned long long unit = memory.mem_unit ? (unsigned long long)memory.mem_unit : 1;
        unsigned long long total = (unsigned long long)memory.totalram * unit / (1024ULL * 1024ULL);
        unsigned long long freeMb = (unsigned long long)memory.freeram * unit / (1024ULL * 1024ULL);
        DevicePrintf("memory: total %llu MiB, free %llu MiB, shared %llu MiB, buffers %llu MiB\n", total, freeMb,
                     (unsigned long long)memory.sharedram * unit / (1024ULL * 1024ULL),
                     (unsigned long long)memory.bufferram * unit / (1024ULL * 1024ULL));
    }
#if defined(__ANDROID__)
    DeviceProperty("ro.product.manufacturer");
    DeviceProperty("ro.product.model");
    DeviceProperty("ro.product.device");
    DeviceProperty("ro.product.board");
    DeviceProperty("ro.board.platform");
    DeviceProperty("ro.hardware");
    DeviceProperty("ro.soc.manufacturer");
    DeviceProperty("ro.soc.model");
    DeviceProperty("ro.product.cpu.abi");
    DeviceProperty("ro.product.cpu.abilist");
    DeviceProperty("ro.build.version.release");
    DeviceProperty("ro.build.version.sdk");
    DeviceProperty("ro.build.fingerprint");
    DeviceProperty("ro.debuggable");
    DeviceProperty("ro.opengles.version");
    DeviceProperty("ro.hardware.egl");
    DeviceProperty("ro.hardware.vulkan");
    DeviceProperty("dalvik.vm.isa.arm64.variant");
#endif
    DeviceFile("/proc/cpuinfo", "/proc/cpuinfo (excerpt)", 2048);
    DeviceFile("/proc/meminfo", "/proc/meminfo (excerpt)", 1024);
    DevicePrintf("--- environment ---\n");
    const char *keys[] = {"GTASA_DATA", "GTASA_USER_DIR", "GTASA_RENDERER", "GTASA_PORT_VIDEOMODE",
                          "GTASA_PORT_WINDOWED", "GTASA_PORT_AUDIO", "GTASA_PORT_SHADOWS", "GTASA_PORT_TRACE"};
    for (int i = 0; i < (int)(sizeof(keys) / sizeof(keys[0])); i++)
    {
        const char *value = getenv(keys[i]);
        DevicePrintf("%s: %s\n", keys[i], value ? value : "(unset)");
    }
}

void FlushOutput()
{
    if (outLength > 0)
    {
        WriteRaw(outBuffer, outLength);
        outLength = 0;
    }
}

void Append(const char *text, int length)
{
    while (length > 0)
    {
        int room = OUT_SIZE - outLength;
        if (room <= 0)
        {
            FlushOutput();
            room = OUT_SIZE;
        }
        int take = length < room ? length : room;
        memcpy(outBuffer + outLength, text, (size_t)take);
        outLength += take;
        text += take;
        length -= take;
    }
}

void Printf(const char *format, ...)
{
    char text[1024];
    va_list args;
    va_start(args, format);
    int length = vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    if (length < 0)
        return;
    if (length >= (int)sizeof(text))
        length = (int)sizeof(text) - 1;
    Append(text, length);
}

void AppendLine(const char *line)
{
    if (line && line[0])
        Printf("%s\n", line);
}

uintptr_t ParseHex(const char *&p)
{
    while (*p == ' ' || *p == '\t')
        p++;
    uintptr_t value = 0;
    for (;;)
    {
        char c = *p;
        int digit;
        if (c >= '0' && c <= '9')
            digit = c - '0';
        else if (c >= 'a' && c <= 'f')
            digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F')
            digit = c - 'A' + 10;
        else
            break;
        value = (value << 4) | (uintptr_t)digit;
        p++;
    }
    return value;
}

bool NextLine(int fd, char *line, int cap, char *buffer, int &position, int &length)
{
    int out = 0;
    for (;;)
    {
        if (position >= length)
        {
            ssize_t got = read(fd, buffer, 1024);
            if (got <= 0)
            {
                line[out] = 0;
                return out > 0;
            }
            position = 0;
            length = (int)got;
        }
        char c = buffer[position++];
        if (c == '\n')
        {
            line[out] = 0;
            return true;
        }
        if (out < cap - 1)
            line[out++] = c;
    }
}

bool ParseMapLine(const char *line, MapInfo &info)
{
    const char *p = line;
    info.found = true;
    info.start = ParseHex(p);
    if (*p != '-')
        return false;
    p++;
    info.end = ParseHex(p);
    while (*p == ' ' || *p == '\t')
        p++;
    if (!p[0] || !p[1] || !p[2] || !p[3])
        return false;
    info.perms[0] = p[0];
    info.perms[1] = p[1];
    info.perms[2] = p[2];
    info.perms[3] = p[3];
    info.perms[4] = 0;
    p += 4;
    info.offset = ParseHex(p);
    while (*p == ' ' || *p == '\t')
        p++;
    while (*p && *p != ' ' && *p != '\t')  // device
        p++;
    while (*p == ' ' || *p == '\t')
        p++;
    while (*p && *p != ' ' && *p != '\t')  // inode
        p++;
    while (*p == ' ' || *p == '\t')
        p++;
    CopyText(info.path, sizeof(info.path), p);
    return info.start < info.end;
}

void ScanMaps(uintptr_t pc, uintptr_t lr, uintptr_t sp, uintptr_t fault)
{
    execMappingCount = 0;
    for (int i = 0; i < MAX_SPECIAL; i++)
        specialMaps[i].found = false;
    uintptr_t addresses[MAX_SPECIAL] = {pc, lr, sp, fault};
    int fd = open("/proc/self/maps", O_RDONLY);
    if (fd < 0)
        return;
    char line[512];
    char readBuffer[1024];
    int position = 0, length = 0;
    while (NextLine(fd, line, sizeof(line), readBuffer, position, length))
    {
        MapInfo info;
        if (!ParseMapLine(line, info))
            continue;
        if (info.perms[2] == 'x' && execMappingCount < MAX_EXEC_MAPS)
        {
            ExecMapping &mapping = execMappings[execMappingCount++];
            mapping.start = info.start;
            mapping.end = info.end;
            mapping.offset = info.offset;
            CopyText(mapping.path, sizeof(mapping.path), info.path);
        }
        for (int i = 0; i < MAX_SPECIAL; i++)
            if (!specialMaps[i].found && addresses[i] >= info.start && addresses[i] < info.end)
                specialMaps[i] = info;
    }
    close(fd);
}

const ExecMapping *FindExec(uintptr_t address)
{
    for (int i = 0; i < execMappingCount; i++)
        if (address >= execMappings[i].start && address < execMappings[i].end)
            return &execMappings[i];
    return NULL;
}

bool IsExecutable(uintptr_t address) { return address && FindExec(address) != NULL; }

bool ReadStack(uintptr_t address, void *out, size_t size, uintptr_t stackStart, uintptr_t stackEnd)
{
    if (!stackStart || address < stackStart || address > stackEnd || size > stackEnd - address)
        return false;
    memcpy(out, (const void *)address, size);
    return true;
}

void GetContextRegisters(const void *context, uintptr_t &pc, uintptr_t &lr, uintptr_t &sp, uintptr_t &fp)
{
    pc = lr = sp = fp = 0;
    if (!context)
        return;
    const ucontext_t *uc = (const ucontext_t *)context;
#if defined(__aarch64__)
    pc = (uintptr_t)uc->uc_mcontext.pc;
    sp = (uintptr_t)uc->uc_mcontext.sp;
    fp = (uintptr_t)uc->uc_mcontext.regs[29];
    lr = (uintptr_t)uc->uc_mcontext.regs[30];
#elif defined(__x86_64__) && !defined(__ANDROID__)
    pc = (uintptr_t)uc->uc_mcontext.gregs[REG_RIP];
    sp = (uintptr_t)uc->uc_mcontext.gregs[REG_RSP];
    fp = (uintptr_t)uc->uc_mcontext.gregs[REG_RBP];
#endif
}

int CollectStack(void *context, uintptr_t pc, uintptr_t lr, uintptr_t sp, uintptr_t fp, uintptr_t *frames,
                 bool *uncertain, int max)
{
    (void)context;
    int count = 0;
    if (pc)
    {
        frames[count] = pc;
        uncertain[count++] = false;
    }
    uintptr_t stackStart = specialMaps[2].found ? specialMaps[2].start : 0;
    uintptr_t stackEnd = specialMaps[2].found ? specialMaps[2].end : 0;
#if defined(__aarch64__)
    // a leaf function may not have made its own frame: the link register still names its caller
    if (lr && lr != pc && IsExecutable(lr) && count < max)
    {
        frames[count] = lr;
        uncertain[count++] = false;
    }
#endif
    uintptr_t frame = fp;
    int guard = 0;
    while (frame && count < max && guard++ < 128)
    {
        if (frame < stackStart || frame > stackEnd || sizeof(uintptr_t) * 2 > stackEnd - frame)
            break;
        uintptr_t previous = 0, returnAddress = 0;
        if (!ReadStack(frame, &previous, sizeof(previous), stackStart, stackEnd) ||
            !ReadStack(frame + sizeof(uintptr_t), &returnAddress, sizeof(returnAddress), stackStart, stackEnd))
            break;
        if (returnAddress && IsExecutable(returnAddress) &&
            (count == 0 || frames[count - 1] != returnAddress))
        {
            frames[count] = returnAddress;
            uncertain[count++] = false;
        }
        if (previous <= frame)
            break;
        frame = previous;
    }
    // a corrupt or omitted frame pointer chain: conservative stack scan for executable addresses
    if (count < 3 && stackStart && stackEnd && sp >= stackStart && sp < stackEnd)
    {
        uintptr_t start = (sp + sizeof(uintptr_t) - 1) & ~(uintptr_t)(sizeof(uintptr_t) - 1);
        uintptr_t end = stackEnd;
        if (end - start > 64 * 1024)
            end = start + 64 * 1024;
        char chunk[512];
        for (uintptr_t at = start; at < end && count < max;)
        {
            size_t size = (size_t)(end - at);
            if (size > sizeof(chunk))
                size = sizeof(chunk);
            if (!ReadStack(at, chunk, size, stackStart, stackEnd))
                break;
            for (size_t offset = 0; offset + sizeof(uintptr_t) <= size && count < max; offset += sizeof(uintptr_t))
            {
                uintptr_t word = 0;
                memcpy(&word, chunk + offset, sizeof(word));
                if (IsExecutable(word) && (count == 0 || frames[count - 1] != word))
                {
                    frames[count] = word;
                    uncertain[count++] = true;
                }
            }
            at += size;
        }
    }
    return count;
}

const char *SignalName(int signal)
{
    switch (signal)
    {
    case SIGSEGV: return "SIGSEGV";
    case SIGBUS: return "SIGBUS";
    case SIGFPE: return "SIGFPE";
    case SIGILL: return "SIGILL";
    case SIGABRT: return "SIGABRT";
    case SIGTRAP: return "SIGTRAP";
    default: return "signal";
    }
}

const char *CodeName(int signal, int code)
{
    switch (signal)
    {
    case SIGSEGV:
        switch (code)
        {
        case SEGV_MAPERR: return "SEGV_MAPERR (address not mapped)";
        case SEGV_ACCERR: return "SEGV_ACCERR (access permission)";
#ifdef SEGV_BNDERR
        case SEGV_BNDERR: return "SEGV_BNDERR (bounds check)";
#endif
#ifdef SEGV_PKUERR
        case SEGV_PKUERR: return "SEGV_PKUERR (protection key)";
#endif
        default: return "SEGV code";
        }
    case SIGBUS:
        switch (code)
        {
        case BUS_ADRALN: return "BUS_ADRALN (invalid alignment)";
        case BUS_ADRERR: return "BUS_ADRERR (nonexistent physical address)";
        case BUS_OBJERR: return "BUS_OBJERR (object error)";
        default: return "SIGBUS code";
        }
    case SIGFPE:
        switch (code)
        {
        case FPE_INTDIV: return "FPE_INTDIV (integer divide by zero)";
        case FPE_INTOVF: return "FPE_INTOVF (integer overflow)";
        case FPE_FLTDIV: return "FPE_FLTDIV (floating point divide by zero)";
        case FPE_FLTOVF: return "FPE_FLTOVF (floating point overflow)";
        case FPE_FLTUND: return "FPE_FLTUND (floating point underflow)";
        case FPE_FLTRES: return "FPE_FLTRES (inexact result)";
        case FPE_FLTINV: return "FPE_FLTINV (invalid operation)";
        case FPE_FLTSUB: return "FPE_FLTSUB (subscript out of range)";
        default: return "SIGFPE code";
        }
    case SIGILL:
        switch (code)
        {
        case ILL_ILLOPC: return "ILL_ILLOPC (illegal opcode)";
        case ILL_ILLOPN: return "ILL_ILLOPN (illegal operand)";
        case ILL_ILLADR: return "ILL_ILLADR (illegal addressing mode)";
        case ILL_ILLTRP: return "ILL_ILLTRP (illegal trap)";
        case ILL_PRVOPC: return "ILL_PRVOPC (privileged opcode)";
        case ILL_PRVREG: return "ILL_PRVREG (privileged register)";
        case ILL_COPROC: return "ILL_COPROC (coprocessor error)";
        case ILL_BADSTK: return "ILL_BADSTK (internal stack error)";
        default: return "SIGILL code";
        }
    case SIGABRT:
        switch (code)
        {
#ifdef SI_TKILL
        case SI_TKILL: return "SI_TKILL (raise/abort)";
#endif
        case SI_USER: return "SI_USER";
#ifdef SI_QUEUE
        case SI_QUEUE: return "SI_QUEUE";
#endif
        default: return "SIGABRT code";
        }
    default:
        return "code";
    }
}

void DescribeReason(int signal, int code, uintptr_t fault, uintptr_t pc, uintptr_t sp, const MapInfo &faultMap,
                    const MapInfo &pcMap)
{
    if (signal == SIGSEGV || signal == SIGBUS)
    {
        if (fault == 0)
            Printf("reason: %s: null pointer dereference at address 0x0\n", SignalName(signal));
        else if (fault < 4096)
            Printf("reason: %s: near-null pointer dereference at address 0x%llx (first page is unmapped)\n",
                   SignalName(signal), (unsigned long long)fault);
        else if (faultMap.found)
            Printf("reason: %s at 0x%llx inside %s [%s] (mapping 0x%llx-0x%llx, permissions %s); %s\n",
                   SignalName(signal), (unsigned long long)fault, PathText(faultMap.path), faultMap.perms,
                   (unsigned long long)faultMap.start, (unsigned long long)faultMap.end, faultMap.perms,
                   CodeName(signal, code));
        else
            Printf("reason: %s at 0x%llx: address is not in any loaded mapping (unmapped); %s\n",
                   SignalName(signal), (unsigned long long)fault, CodeName(signal, code));
        if (!pcMap.found || pcMap.perms[2] != 'x')
            Printf("reason: pc 0x%llx is not in an executable mapping (corrupt return address, bad function "
                   "pointer, or jump to data)\n",
                   (unsigned long long)pc);
        if (specialMaps[2].found && fault < specialMaps[2].start &&
            specialMaps[2].start - fault < 64 * 1024 && sp >= specialMaps[2].start && sp < specialMaps[2].end)
            Printf("reason: fault address is just below the thread's stack mapping (possible stack overflow)\n");
    }
    else if (signal == SIGABRT)
        Printf("reason: SIGABRT: abort()/assertion/raise() called; %s. Check the stack and the log just before "
               "this line.\n",
               CodeName(signal, code));
    else if (signal == SIGFPE)
        Printf("reason: SIGFPE: floating point or divide exception; %s\n", CodeName(signal, code));
    else if (signal == SIGILL)
        Printf("reason: SIGILL: illegal instruction; %s; pc 0x%llx in %s\n", CodeName(signal, code),
               (unsigned long long)pc, pcMap.found ? PathText(pcMap.path) : "unmapped memory");
    else
        Printf("reason: %s (%d); %s\n", SignalName(signal), code, CodeName(signal, code));
}

void PrintMapLine(const char *label, uintptr_t address, const MapInfo &info)
{
    if (info.found)
        Printf("%s 0x%llx -> 0x%llx-0x%llx %s offset 0x%llx %s\n", label, (unsigned long long)address,
               (unsigned long long)info.start, (unsigned long long)info.end, info.perms,
               (unsigned long long)info.offset, PathText(info.path));
    else
        Printf("%s 0x%llx -> not in any mapping\n", label, (unsigned long long)address);
}

void PrintRegisters(void *context)
{
    if (!context)
    {
        Printf("registers: unavailable (no signal context)\n");
        return;
    }
    const ucontext_t *uc = (const ucontext_t *)context;
#if defined(__aarch64__)
    for (int i = 0; i < 28; i += 4)
        Printf("regs x%d-x%d: %016llx %016llx %016llx %016llx\n", i, i + 3,
               (unsigned long long)uc->uc_mcontext.regs[i],
               (unsigned long long)uc->uc_mcontext.regs[i + 1],
               (unsigned long long)uc->uc_mcontext.regs[i + 2],
               (unsigned long long)uc->uc_mcontext.regs[i + 3]);
    Printf("regs x28=%016llx x29(fp)=%016llx x30(lr)=%016llx\n",
           (unsigned long long)uc->uc_mcontext.regs[28],
           (unsigned long long)uc->uc_mcontext.regs[29],
           (unsigned long long)uc->uc_mcontext.regs[30]);
    Printf("regs sp=%016llx pc=%016llx pstate=%016llx fault_address=%016llx\n",
           (unsigned long long)uc->uc_mcontext.sp, (unsigned long long)uc->uc_mcontext.pc,
           (unsigned long long)uc->uc_mcontext.pstate,
           (unsigned long long)uc->uc_mcontext.fault_address);
#elif defined(__x86_64__) && !defined(__ANDROID__)
    const greg_t *g = uc->uc_mcontext.gregs;
    Printf("regs rax=%016llx rbx=%016llx rcx=%016llx rdx=%016llx\n", (unsigned long long)g[REG_RAX],
           (unsigned long long)g[REG_RBX], (unsigned long long)g[REG_RCX], (unsigned long long)g[REG_RDX]);
    Printf("regs rsi=%016llx rdi=%016llx rbp=%016llx rsp=%016llx\n", (unsigned long long)g[REG_RSI],
           (unsigned long long)g[REG_RDI], (unsigned long long)g[REG_RBP], (unsigned long long)g[REG_RSP]);
    Printf("regs r8=%016llx r9=%016llx r10=%016llx r11=%016llx\n", (unsigned long long)g[REG_R8],
           (unsigned long long)g[REG_R9], (unsigned long long)g[REG_R10], (unsigned long long)g[REG_R11]);
    Printf("regs r12=%016llx r13=%016llx r14=%016llx r15=%016llx\n", (unsigned long long)g[REG_R12],
           (unsigned long long)g[REG_R13], (unsigned long long)g[REG_R14], (unsigned long long)g[REG_R15]);
    Printf("regs rip=%016llx eflags=%016llx\n", (unsigned long long)g[REG_RIP], (unsigned long long)g[REG_EFL]);
#else
    Printf("registers: not dumped on this architecture (content=%p)\n", context);
#endif
}

void ReadThreadName(int tid, char *out, int cap)
{
    char path[64];
    snprintf(path, sizeof(path), "/proc/self/task/%d/comm", tid);
    int fd = open(path, O_RDONLY);
    int length = 0;
    if (fd >= 0)
    {
        ssize_t got = read(fd, out, (size_t)(cap - 1));
        close(fd);
        if (got > 0)
            length = (int)got;
    }
    while (length > 0 && (out[length - 1] == '\n' || out[length - 1] == '\r'))
        length--;
    out[length] = 0;
}

void DumpStatus()
{
    int fd = open("/proc/self/status", O_RDONLY);
    if (fd < 0)
        return;
    char buffer[1024];
    ssize_t got;
    Printf("--- /proc/self/status ---\n");
    while ((got = read(fd, buffer, sizeof(buffer))) > 0)
        Append(buffer, (int)got);
    close(fd);
    if (outLength > 0 && outBuffer[outLength - 1] != '\n')
        Printf("\n");
}

void PrintDetails(const char *details)
{
    if (!details || !details[0])
        return;
    int length = (int)strlen(details);
    Append(details, length);
    if (length == 0 || details[length - 1] != '\n')
        Printf("\n");
}

unsigned long long TraceNowNs()
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;
    return (unsigned long long)ts.tv_sec * 1000000000ULL + (unsigned long long)ts.tv_nsec;
}

int TraceTid()
{
    return (int)syscall(SYS_gettid);
}

void PrintTrace()
{
    Printf("--- last traced game stage ---\n");
    if (traceStage[0])
    {
        unsigned long long now = TraceNowNs();
        double ageMs = traceStageStartNs && now >= traceStageStartNs
                           ? (double)(now - traceStageStartNs) / 1000000.0
                           : -1.0;
        Printf("stage: %s (thread %d, %.1f ms before the report)\n", traceStage, traceStageTid, ageMs);
    }
    else
        Printf("(no stage recorded)\n");
    unsigned total = __atomic_load_n(&traceTotal, __ATOMIC_ACQUIRE);
    unsigned shown = total < (unsigned)TRACE_EVENT_MAX ? total : (unsigned)TRACE_EVENT_MAX;
    Printf("--- recent trace events (last %u of %u, oldest first) ---\n", shown, total);
    if (shown == 0)
    {
        Printf("(none)\n");
        return;
    }
    unsigned first = total - shown;
    unsigned long long oldest = traceEvents[first % TRACE_EVENT_MAX].timeNs;
    for (unsigned i = first; i < total; i++)
    {
        const TraceEvent &e = traceEvents[i % TRACE_EVENT_MAX];
        double relMs = e.timeNs >= oldest ? (double)(e.timeNs - oldest) / 1000000.0 : 0.0;
        Printf("[+%9.1f ms] [t%d] [%s] %s\n", relMs, e.tid, e.tag, e.text);
    }
}

bool PreadAll(int fd, void *buffer, size_t size, off_t offset)
{
    char *p = (char *)buffer;
    size_t done = 0;
    while (done < size)
    {
        ssize_t got = pread(fd, p + done, size - done, offset + (off_t)done);
        if (got <= 0)
            return false;
        done += (size_t)got;
    }
    return true;
}

// Name one code address from the ELF file that backs its executable mapping.
// Android stores each native library uncompressed in base.apk: the mapping's
// file offset is the embedded ELF's start (first PT_LOAD has offset 0), so the
// ELF headers, section table and .dynsym are read from the APK. Other shared
// objects are read from their own file. The nearest function symbol whose
// range contains the address is returned as "name+0xoffset".
bool FindElfSymbol(uintptr_t address, const ExecMapping *mapping, char *out, int cap)
{
    if (!mapping || !mapping->path[0] || mapping->path[0] != '/')
        return false;
    int fd = open(mapping->path, O_RDONLY);
    if (fd < 0)
        return false;
    static Elf64_Ehdr eh;
    static Elf64_Phdr phdrs[32];
    static Elf64_Shdr shdrs[128];
    static char symChunk[128 * sizeof(Elf64_Sym)];
    static char nameBuffer[512];
    bool ok = false;
    off_t elfStart = (off_t)mapping->offset;
    if (!PreadAll(fd, &eh, sizeof(eh), elfStart) || memcmp(eh.e_ident, ELFMAG, SELFMAG) != 0 ||
        eh.e_ident[EI_CLASS] != ELFCLASS64)
    {
        elfStart = 0;
        if (!PreadAll(fd, &eh, sizeof(eh), 0) || memcmp(eh.e_ident, ELFMAG, SELFMAG) != 0 ||
            eh.e_ident[EI_CLASS] != ELFCLASS64)
        {
            close(fd);
            return false;
        }
    }
    uintptr_t fileOffset = (uintptr_t)((off_t)mapping->offset - elfStart) + (address - mapping->start);
    uintptr_t vaddr = fileOffset;
    if (eh.e_phnum > 0 && eh.e_phnum <= 32 && eh.e_phentsize == sizeof(Elf64_Phdr) &&
        PreadAll(fd, phdrs, sizeof(Elf64_Phdr) * eh.e_phnum, (off_t)eh.e_phoff))
    {
        bool found = false;
        for (int i = 0; i < eh.e_phnum; i++)
        {
            if (phdrs[i].p_type != PT_LOAD)
                continue;
            if (fileOffset >= phdrs[i].p_offset && fileOffset < phdrs[i].p_offset + phdrs[i].p_filesz)
            {
                vaddr = (uintptr_t)phdrs[i].p_vaddr + (fileOffset - (uintptr_t)phdrs[i].p_offset);
                found = true;
                break;
            }
        }
        if (!found)
            vaddr = fileOffset;
    }
    if (eh.e_shoff == 0 || eh.e_shnum == 0 || eh.e_shnum > 128 || eh.e_shentsize != sizeof(Elf64_Shdr) ||
        !PreadAll(fd, shdrs, sizeof(Elf64_Shdr) * eh.e_shnum, (off_t)eh.e_shoff))
    {
        close(fd);
        return false;
    }
    int symIndex = -1;
    for (int i = 0; i < eh.e_shnum; i++)
    {
        if (shdrs[i].sh_type == SHT_DYNSYM)
        {
            symIndex = i;
            break;
        }
        if (symIndex < 0 && shdrs[i].sh_type == SHT_SYMTAB)
            symIndex = i;
    }
    if (symIndex < 0 || shdrs[symIndex].sh_link >= eh.e_shnum)
    {
        close(fd);
        return false;
    }
    const Elf64_Shdr &symSh = shdrs[symIndex];
    const Elf64_Shdr &strSh = shdrs[symSh.sh_link];
    unsigned count = (unsigned)(symSh.sh_size / sizeof(Elf64_Sym));
    unsigned bestName = 0;
    uintptr_t bestValue = 0;
    bool bestIsFunc = false;
    bool haveBest = false;
    unsigned perChunk = (unsigned)(sizeof(symChunk) / sizeof(Elf64_Sym));
    for (unsigned base = 0; base < count; base += perChunk)
    {
        unsigned take = count - base;
        if (take > perChunk)
            take = perChunk;
        if (!PreadAll(fd, symChunk, (size_t)take * sizeof(Elf64_Sym),
                      (off_t)(symSh.sh_offset + (uint64_t)base * sizeof(Elf64_Sym))))
            break;
        const Elf64_Sym *syms = (const Elf64_Sym *)symChunk;
        for (unsigned i = 0; i < take; i++)
        {
            const Elf64_Sym &s = syms[i];
            unsigned type = ELF64_ST_TYPE(s.st_info);
            if (type != STT_FUNC && !(type == STT_NOTYPE && s.st_size != 0))
                continue;
            if (s.st_value == 0 || s.st_name == 0 || vaddr < s.st_value)
                continue;
            if (s.st_size != 0)
            {
                if (vaddr >= s.st_value + s.st_size)
                    continue;
            }
            else if (vaddr - s.st_value > 0x4000)
                continue;
            bool isFunc = type == STT_FUNC;
            if (!haveBest || s.st_value > bestValue || (s.st_value == bestValue && isFunc && !bestIsFunc))
            {
                haveBest = true;
                bestValue = (uintptr_t)s.st_value;
                bestName = (unsigned)s.st_name;
                bestIsFunc = isFunc;
            }
        }
    }
    if (haveBest && bestName < strSh.sh_size)
    {
        unsigned room = (unsigned)(strSh.sh_size - bestName);
        unsigned want = room < sizeof(nameBuffer) - 1 ? room : (unsigned)(sizeof(nameBuffer) - 1);
        if (want > 0 && PreadAll(fd, nameBuffer, want, (off_t)(strSh.sh_offset + bestName)))
        {
            nameBuffer[want] = 0;
            if (nameBuffer[0] != 0)
            {
                const char *name = nameBuffer;
                static char demangled[1024];
                if (strlen(nameBuffer) < 400)
                {
                    size_t demangledLen = sizeof(demangled);
                    int status = 0;
                    char *readable = abi::__cxa_demangle(nameBuffer, demangled, &demangledLen, &status);
                    if (status == 0 && readable != NULL)
                        name = readable;
                }
                snprintf(out, (size_t)cap, "%s+0x%llx", name, (unsigned long long)(vaddr - bestValue));
                ok = true;
            }
        }
    }
    close(fd);
    return ok;
}

}  // namespace

extern "C" void PortTraceEvent(const char *tag, const char *text)
{
    unsigned seq = __atomic_fetch_add(&traceTotal, 1, __ATOMIC_RELAXED);
    TraceEvent &e = traceEvents[seq % TRACE_EVENT_MAX];
    e.timeNs = TraceNowNs();
    e.tid = TraceTid();
    CopyText(e.tag, sizeof(e.tag), tag ? tag : "");
    CopyText(e.text, sizeof(e.text), text ? text : "");
}

extern "C" void PortTraceStage(const char *stage)
{
    CopyText(traceStage, sizeof(traceStage), stage ? stage : "");
    traceStageStartNs = TraceNowNs();
    traceStageTid = TraceTid();
}

void PortCrashReport(int signal, siginfo_t *info, void *context, const char *details)
{
    if (__atomic_exchange_n(&inCrash, 1, __ATOMIC_ACQ_REL))
    {
        const char *nested = "\n*** CRASH: nested fatal signal while writing crash report\n";
        WriteRaw(nested, (int)strlen(nested));
        return;
    }
    outLength = 0;
#if !defined(__ANDROID__)
    if (crashLogFd < 0)
    {
        const char *path = crashLogPath[0] ? crashLogPath : "crash.log";
        crashLogFd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0644);
    }
#endif
    uintptr_t fault = info ? (uintptr_t)info->si_addr : 0;
    int code = info ? info->si_code : 0;
    uintptr_t pc, lr, sp, fp;
    GetContextRegisters(context, pc, lr, sp, fp);
    ScanMaps(pc, lr, sp, fault);
    uintptr_t frames[MAX_FRAMES];
    bool uncertain[MAX_FRAMES];
    int frameCount = CollectStack(context, pc, lr, sp, fp, frames, uncertain, MAX_FRAMES);
    int tid = (int)syscall(SYS_gettid);
    char threadName[64];
    ReadThreadName(tid, threadName, sizeof(threadName));

    Printf("\n*** CRASH: signal %d (%s) code %d (%s) fault 0x%llx pc 0x%llx lr 0x%llx sp 0x%llx tid %d\n", signal,
           SignalName(signal), code, CodeName(signal, code), (unsigned long long)fault,
           (unsigned long long)pc, (unsigned long long)lr, (unsigned long long)sp, tid);
    Printf("build: GTA SA Port %s, %s %s, %s, compiled %s %s\n", versionText,
#if defined(__aarch64__)
           "arm64",
#elif defined(__x86_64__)
           "x86-64",
#else
           "unknown-arch",
#endif
           "crash-report-v2",
#if defined(GTASA_CRASH_DEBUG_BUILD)
           "debug/Vulkan APK",
#else
           "release APK",
#endif
           __DATE__, __TIME__);
    Printf("process: pid %d, thread %d \"%s\", fatal signal, alternate stack\n", (int)getpid(), tid, threadName);
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) == 0)
        Printf("when: unix %lld, monotonic %lld.%03lld s\n", (long long)time(NULL), (long long)now.tv_sec,
               (long long)(now.tv_nsec / 1000000));
    PrintDetails(details);
    PrintTrace();
    Printf("--- device and hardware ---\n");
    if (deviceInfoLength)
        Append(deviceInfo, deviceInfoLength);
    else
        Printf("(unavailable)\n");
    if (deviceInfoLength && deviceInfo[deviceInfoLength - 1] != '\n')
        Printf("\n");
    DescribeReason(signal, code, fault, pc, sp, specialMaps[3], specialMaps[0]);
    PrintMapLine("pc map:", pc, specialMaps[0]);
    PrintMapLine("lr map:", lr, specialMaps[1]);
    PrintMapLine("sp map:", sp, specialMaps[2]);
    PrintMapLine("fault map:", fault, specialMaps[3]);
    PrintRegisters(context);
    Printf("stack trace (%d frames; #0 is the faulting pc, later frames are return addresses):\n", frameCount);
    for (int i = 0; i < frameCount; i++)
    {
        const ExecMapping *mapping = FindExec(frames[i]);
        if (mapping)
        {
            uintptr_t base = mapping->start - mapping->offset;
            uintptr_t offset = frames[i] - base;
            char symbol[512];
            symbol[0] = 0;
            // Frames after #0 are return addresses: name the call, the byte before the return address
            FindElfSymbol(i == 0 ? frames[i] : frames[i] - 1, mapping, symbol, (int)sizeof(symbol));
            Printf("  #%02d%s 0x%llx %s+0x%llx (base 0x%llx, file offset 0x%llx)%s%s\n", i,
                   uncertain[i] ? "?" : " ", (unsigned long long)frames[i], PathText(mapping->path),
                   (unsigned long long)offset, (unsigned long long)base, (unsigned long long)offset,
                   symbol[0] ? " " : "", symbol);
        }
        else
            Printf("  #%02d%s 0x%llx (not in an executable mapping)\n", i, uncertain[i] ? "?" : " ",
                   (unsigned long long)frames[i]);
    }
    Printf("executable mappings (%d%s):\n", execMappingCount,
           execMappingCount == MAX_EXEC_MAPS ? ", truncated" : "");
    for (int i = 0; i < execMappingCount; i++)
    {
        const ExecMapping &mapping = execMappings[i];
        Printf("  0x%llx-0x%llx offset 0x%llx %s\n", (unsigned long long)mapping.start,
               (unsigned long long)mapping.end, (unsigned long long)mapping.offset, PathText(mapping.path));
    }
    DumpStatus();
    Printf("*** CRASH END\n");
    FlushOutput();
}

extern "C" void PortCrashSetVersion(const char *version)
{
    CopyText(versionText, sizeof(versionText), version ? version : "unknown");
}

extern "C" void PortCrashPrepare(const char *logPath)
{
    CollectDeviceInfo();
#if !defined(__ANDROID__)
    if (logPath && logPath[0])
    {
        CopyText(crashLogPath, sizeof(crashLogPath), logPath);
        if (crashLogFd >= 0)
            close(crashLogFd);
        crashLogFd = open(crashLogPath, O_WRONLY | O_CREAT | O_APPEND, 0644);
    }
#else
    (void)logPath;
#endif
}

#else

void PortCrashReport(int, siginfo_t *, void *, const char *) {}

extern "C" void PortCrashPrepare(const char *) {}

extern "C" void PortCrashSetVersion(const char *version) { (void)version; }

extern "C" void PortTraceEvent(const char *, const char *) {}

extern "C" void PortTraceStage(const char *) {}

#endif
