/* Game data: the hardware catalogue (fictional brands, realistic figures),
 * the software catalogue (real open-source projects), the thirteen
 * exhibitions, the diagnostics the cluster report explains, and HPC tips.
 *
 * Field meaning by category (Item.a .. Item.d, Item.kind):
 *   CPU     a cores, b MHz, c FP64 FLOPs/cycle/core, d memory channels, kind socket
 *   BOARD   a sockets, b DIMM slots, c PCIe x16 slots, d U | ram type << 8, kind socket
 *   RAM     a GB per DIMM, b MT/s, kind RAM type
 *   GPU/NPU/FPGA a FP64 in 0.1 TFLOP/s, b memory GB, c AI TFLOP/s (BF16), kind API
 *   NIC     a Gb/s, kind fabric
 *   SWITCH  a ports, b Gb/s, kind fabric
 *   COOL    a max W per node, b PUE x 100, kind cooling type, watts per node
 *   PSU     a W, b efficiency %
 *   RACK    a U, b kW
 *   STORAGE a TB, b GB/s, d U
 *   SW      kind layer, a dependency mask (1 << LY_*), b quality %, c API, d SWX_* code
 * Prices are euros at market index 1.0; brands are invented. */
#include "on.h"
#include "gen/assets.h"

#define DDR4U(u) ((uint16_t)((u) | (RAM_DDR4 << 8)))
#define DDR5U(u) ((uint16_t)((u) | (RAM_DDR5 << 8)))
#define DEP(l) (1u << (l))

enum {
  B_QUANTIX, B_NEOARM, B_OPENVOLT, B_TERAFORGE, B_VECTRA, B_TENSORIA,
  B_GATEWEAVE, B_BOARDWERK, B_SOCKETEER, B_MEMORIX, B_FROSTBYTE, B_AQUAFLUX,
  B_DEEPDIP, B_MESHWORKS, B_FABRICO, B_PETAVAULT, B_VOLTAGEN, B_RACKSTAR,
  B_LINUXHUB, B_HPCSTACK, B_IODATA, B_SCILIBS, B_COFFEE, B_INFO
};

const Brand on_brands[BRAND_COUNT] = {
  {"QUANTIX", ACC_BLUE, BRAND_HW},     {"NEOARM", ACC_GREEN, BRAND_HW},
  {"OPENVOLT", ACC_GOLD, BRAND_HW},    {"TERAFORGE", ACC_RED, BRAND_HW},
  {"VECTRA", ACC_CYAN, BRAND_HW},      {"TENSORIA", ACC_ORANGE, BRAND_HW},
  {"GATEWEAVE", ACC_PURPLE, BRAND_HW}, {"BOARDWERK", ACC_PCB, BRAND_HW},
  {"SOCKETEER", ACC_TEAL, BRAND_HW},   {"MEMORIX", ACC_MAGENTA, BRAND_HW},
  {"FROSTBYTE", ACC_STEEL, BRAND_HW},  {"AQUAFLUX", ACC_BLUE, BRAND_HW},
  {"DEEPDIP", ACC_TEAL, BRAND_HW},     {"MESHWORKS", ACC_ORANGE, BRAND_HW},
  {"FABRICO", ACC_PURPLE, BRAND_HW},   {"PETAVAULT", ACC_STEEL, BRAND_HW},
  {"VOLTAGEN", ACC_GOLD, BRAND_HW},    {"RACKSTAR", ACC_RED, BRAND_HW},
  {"LINUX HUB", ACC_GREEN, BRAND_SW},  {"HPC STACK", ACC_MAGENTA, BRAND_SW},
  {"IO & DATA", ACC_CYAN, BRAND_SW},   {"SCI LIBS", ACC_GOLD, BRAND_SW},
  {"COFFEE BAR", ACC_WOOD, BRAND_COFFEE}, {"INFO DESK", ACC_BLUE, BRAND_INFO},
  /* the rival companies' booths (fictional) */
  {"EMPIRE", ACC_RED, BRAND_EVIL},     {"CLOUD CO.", ACC_STEEL, BRAND_EVIL},
  {"skAInet", ACC_MAGENTA, BRAND_EVIL}, {"ACIDGREEN", ACC_GREEN, BRAND_EVIL},
};

const Item on_items[] = {
  /* CPUs */
  {"Q-Core 6230", CAT_CPU, B_QUANTIX, 0, SOCK_QX4, 900, 20, 2100, 32, 6, 125},
  {"Q-Core 7432", CAT_CPU, B_QUANTIX, 0, SOCK_QX5, 2900, 32, 2800, 32, 8, 250},
  {"Q-Core 9664", CAT_CPU, B_QUANTIX, 1, SOCK_QX5, 6800, 64, 2600, 32, 12, 320},
  {"Q-Core X128", CAT_CPU, B_QUANTIX, 2, SOCK_QX6, 11500, 128, 2400, 32, 12, 400},
  {"Q-Core X192", CAT_CPU, B_QUANTIX, 3, SOCK_QX6, 15900, 192, 2500, 32, 16, 500},
  {"Grenadier 72", CAT_CPU, B_NEOARM, 0, SOCK_NA1, 3600, 72, 3000, 16, 8, 230},
  {"Grenadier 144", CAT_CPU, B_NEOARM, 2, SOCK_NA2, 7900, 144, 3100, 16, 12, 350},
  /* RISC-V: the open instruction set (vector extension, 16 FP64 FLOPs/cycle) */
  {"RV-48 Spark", CAT_CPU, B_OPENVOLT, 0, SOCK_RV1, 1100, 48, 1800, 8, 8, 120},
  {"RV-64 Volta", CAT_CPU, B_OPENVOLT, 1, SOCK_RV1, 1900, 64, 2000, 16, 8, 150},
  {"RV-128 Ohm", CAT_CPU, B_OPENVOLT, 2, SOCK_RV2, 3400, 128, 2600, 16, 12, 220},
  {"RV-256 Joule", CAT_CPU, B_OPENVOLT, 3, SOCK_RV2, 5500, 256, 2400, 16, 12, 300},
  /* motherboards */
  {"BW-Legacy 2S", CAT_BOARD, B_BOARDWERK, 0, SOCK_QX4, 450, 2, 16, 2, DDR4U(1), 60},
  {"BW-1S Prime", CAT_BOARD, B_BOARDWERK, 0, SOCK_QX5, 900, 1, 12, 2, DDR5U(1), 70},
  {"BW-2S Duo", CAT_BOARD, B_BOARDWERK, 0, SOCK_QX5, 1800, 2, 24, 4, DDR5U(2), 90},
  {"BW-G8 Titan", CAT_BOARD, B_BOARDWERK, 1, SOCK_QX5, 4800, 2, 24, 8, DDR5U(4), 140},
  {"BW-X2 Hyper", CAT_BOARD, B_BOARDWERK, 2, SOCK_QX6, 2600, 2, 32, 4, DDR5U(2), 100},
  {"BW-X8 Colossus", CAT_BOARD, B_BOARDWERK, 2, SOCK_QX6, 6900, 2, 32, 8, DDR5U(4), 160},
  {"SK-ARM2", CAT_BOARD, B_SOCKETEER, 0, SOCK_NA1, 1600, 2, 16, 4, DDR5U(2), 80},
  {"SK-ARM-G4", CAT_BOARD, B_SOCKETEER, 2, SOCK_NA2, 3900, 1, 12, 4, DDR5U(1), 90},
  {"SK-RV1", CAT_BOARD, B_SOCKETEER, 0, SOCK_RV1, 600, 1, 8, 2, DDR5U(1), 50},
  {"SK-RV2 Duo", CAT_BOARD, B_SOCKETEER, 3, SOCK_RV2, 1700, 2, 24, 4, DDR5U(2), 80},
  /* memory */
  {"16GB DDR4-3200", CAT_RAM, B_MEMORIX, 0, RAM_DDR4, 45, 16, 3200, 0, 0, 4},
  {"32GB DDR5-4800", CAT_RAM, B_MEMORIX, 0, RAM_DDR5, 120, 32, 4800, 0, 0, 5},
  {"64GB DDR5-5600", CAT_RAM, B_MEMORIX, 1, RAM_DDR5, 260, 64, 5600, 0, 0, 7},
  {"128GB DDR5-6400", CAT_RAM, B_MEMORIX, 2, RAM_DDR5, 620, 128, 6400, 0, 0, 10},
  {"256GB MRDIMM-8800", CAT_RAM, B_MEMORIX, 3, RAM_DDR5, 1500, 256, 8800, 0, 0, 14},
  /* GPUs */
  {"TF-100", CAT_GPU, B_TERAFORGE, 0, API_HIP, 9500, 260, 64, 380, 0, 500},
  {"TF-300", CAT_GPU, B_TERAFORGE, 1, API_HIP, 17500, 610, 128, 1300, 0, 750},
  {"TF-500", CAT_GPU, B_TERAFORGE, 2, API_HIP, 24000, 820, 192, 2600, 0, 1000},
  {"TF-900", CAT_GPU, B_TERAFORGE, 3, API_HIP, 32000, 1200, 288, 5000, 0, 1200},
  {"V-Max 1100", CAT_GPU, B_VECTRA, 0, API_SYCL, 7900, 220, 48, 400, 0, 450},
  {"V-Max 2200", CAT_GPU, B_VECTRA, 1, API_SYCL, 13900, 520, 96, 1000, 0, 600},
  {"Flux 3000", CAT_GPU, B_VECTRA, 2, API_SYCL, 19000, 750, 144, 2000, 0, 800},
  {"Flux 5000", CAT_GPU, B_VECTRA, 3, API_SYCL, 26000, 1050, 256, 3800, 0, 1000},
  /* AI accelerators: no FP64 at all */
  {"T-Core 2", CAT_NPU, B_TENSORIA, 0, API_XLA, 6000, 0, 32, 900, 0, 300},
  {"T-Core 4", CAT_NPU, B_TENSORIA, 1, API_XLA, 9500, 0, 64, 1800, 0, 400},
  {"T-Core 6 Max", CAT_NPU, B_TENSORIA, 2, API_XLA, 14000, 0, 128, 4000, 0, 600},
  /* FPGAs */
  {"Loom 1", CAT_FPGA, B_GATEWEAVE, 0, API_OCL, 4500, 12, 16, 150, 0, 150},
  {"Loom 3X", CAT_FPGA, B_GATEWEAVE, 2, API_OCL, 8000, 30, 32, 600, 0, 225},
  /* RISC-V many-core vector accelerators, programmed through OpenCL (PoCL) */
  {"RV-Vec 300", CAT_GPU, B_OPENVOLT, 1, API_OCL, 8500, 300, 64, 600, 0, 350},
  {"RV-Vec 700", CAT_GPU, B_OPENVOLT, 3, API_OCL, 16000, 700, 128, 1500, 0, 500},
  /* network adapters */
  {"ME-25 Ethernet", CAT_NIC, B_MESHWORKS, 0, FAB_ETH, 300, 25, 0, 0, 0, 12},
  {"ME-100 Ethernet", CAT_NIC, B_MESHWORKS, 0, FAB_ETH, 800, 100, 0, 0, 0, 20},
  {"ME-400 RoCE", CAT_NIC, B_MESHWORKS, 2, FAB_ETH, 2200, 400, 0, 0, 0, 30},
  {"RV-DPU 200", CAT_NIC, B_OPENVOLT, 1, FAB_ETH, 1500, 200, 0, 0, 0, 25},   /* RISC-V SmartNIC */
  {"HDR-200 IB HCA", CAT_NIC, B_FABRICO, 0, FAB_IB, 1300, 200, 0, 0, 0, 20},
  {"NDR-400 IB HCA", CAT_NIC, B_FABRICO, 1, FAB_IB, 2000, 400, 0, 0, 0, 25},
  {"XDR-800 IB HCA", CAT_NIC, B_FABRICO, 3, FAB_IB, 3400, 800, 0, 0, 0, 35},
  /* switches */
  {"MS-32 100GbE", CAT_SWITCH, B_MESHWORKS, 0, FAB_ETH, 9000, 32, 100, 0, 0, 400},
  {"MS-64 400GbE", CAT_SWITCH, B_MESHWORKS, 2, FAB_ETH, 38000, 64, 400, 0, 0, 1500},
  {"QS-40 HDR IB", CAT_SWITCH, B_FABRICO, 0, FAB_IB, 16000, 40, 200, 0, 0, 600},
  {"QS-64 NDR IB", CAT_SWITCH, B_FABRICO, 1, FAB_IB, 32000, 64, 400, 0, 0, 1100},
  {"QS-144 XDR IB", CAT_SWITCH, B_FABRICO, 3, FAB_IB, 95000, 144, 800, 0, 0, 2500},
  /* cooling (per node) */
  {"AirTower", CAT_COOL, B_FROSTBYTE, 0, COOL_AIR, 150, 900, 145, 0, 0, 20},
  {"AirMax HP", CAT_COOL, B_FROSTBYTE, 0, COOL_AIR, 350, 1600, 140, 0, 0, 35},
  {"ColdPlate DLC", CAT_COOL, B_AQUAFLUX, 0, COOL_DLC, 1200, 4500, 112, 0, 0, 15},
  {"ColdPlate Pro", CAT_COOL, B_AQUAFLUX, 2, COOL_DLC, 2000, 9000, 108, 0, 0, 20},
  {"Immersion Bay", CAT_COOL, B_DEEPDIP, 3, COOL_IMM, 2500, 14000, 104, 0, 0, 10},
  /* power supplies (per node) */
  {"PS-1200 Platinum", CAT_PSU, B_VOLTAGEN, 0, 0, 220, 1200, 94, 0, 0, 0},
  {"PS-2400 Titanium", CAT_PSU, B_VOLTAGEN, 0, 0, 480, 2400, 96, 0, 0, 0},
  {"PS-5400 Titanium", CAT_PSU, B_VOLTAGEN, 0, 0, 950, 5400, 96, 0, 0, 0},
  {"PS-10K Busbar", CAT_PSU, B_VOLTAGEN, 2, 0, 1800, 10000, 97, 0, 0, 0},
  /* racks */
  {"R42 Classic", CAT_RACK, B_RACKSTAR, 0, 0, 2500, 42, 30, 0, 0, 0},
  {"R48 Liquid", CAT_RACK, B_RACKSTAR, 1, 0, 9000, 48, 120, 0, 0, 0},
  {"R52 Exa", CAT_RACK, B_RACKSTAR, 3, 0, 18000, 52, 250, 0, 0, 0},
  /* storage servers */
  {"PV-200 Disk", CAT_STORAGE, B_PETAVAULT, 0, 0, 18000, 200, 10, 0, 2, 800},
  {"PV-1000 NVMe", CAT_STORAGE, B_PETAVAULT, 1, 0, 65000, 1000, 60, 0, 2, 1500},
  {"PV-5000 Flash", CAT_STORAGE, B_PETAVAULT, 3, 0, 190000, 5000, 250, 0, 4, 3000},
  /* software: operating systems */
  {"Rocky Linux", CAT_SW, B_LINUXHUB, 0, LY_OS, 0, 0, 100, 0, SWX_NONE, 0},
  {"AlmaLinux", CAT_SW, B_LINUXHUB, 0, LY_OS, 0, 0, 100, 0, SWX_NONE, 0},
  {"Debian", CAT_SW, B_LINUXHUB, 0, LY_OS, 0, 0, 100, 0, SWX_NONE, 0},
  {"Ubuntu Server", CAT_SW, B_LINUXHUB, 0, LY_OS, 0, 0, 100, 0, SWX_NONE, 0},
  {"openSUSE Leap", CAT_SW, B_LINUXHUB, 1, LY_OS, 0, 0, 100, 0, SWX_NONE, 0},
  /* provisioning */
  {"Warewulf", CAT_SW, B_LINUXHUB, 0, LY_PROV, 0, DEP(LY_OS), 105, 0, SWX_NONE, 0},
  {"xCAT", CAT_SW, B_LINUXHUB, 1, LY_PROV, 0, DEP(LY_OS), 103, 0, SWX_NONE, 0},
  /* accelerator runtimes */
  {"ROCm", CAT_SW, B_HPCSTACK, 0, LY_RUNTIME, 0, DEP(LY_OS), 100, API_HIP, SWX_ROCM, 0},
  {"oneAPI Level Zero", CAT_SW, B_HPCSTACK, 0, LY_RUNTIME, 0, DEP(LY_OS), 100, API_SYCL, SWX_L0, 0},
  {"OpenXLA", CAT_SW, B_HPCSTACK, 1, LY_RUNTIME, 0, DEP(LY_OS), 100, API_XLA, SWX_XLA, 0},
  {"PoCL (OpenCL)", CAT_SW, B_HPCSTACK, 1, LY_RUNTIME, 0, DEP(LY_OS), 100, API_OCL, SWX_POCL, 0},
  /* fabric libraries */
  {"UCX", CAT_SW, B_HPCSTACK, 0, LY_FABRIC, 0, DEP(LY_OS), 100, 0, SWX_UCX, 0},
  {"libfabric (OFI)", CAT_SW, B_HPCSTACK, 1, LY_FABRIC, 0, DEP(LY_OS), 99, 0, SWX_OFI, 0},
  /* MPI */
  {"Open MPI", CAT_SW, B_HPCSTACK, 0, LY_MPI, 0, DEP(LY_OS), 100, 0, SWX_OMPI, 0},
  {"MPICH", CAT_SW, B_HPCSTACK, 0, LY_MPI, 0, DEP(LY_OS), 99, 0, SWX_MPICH, 0},
  {"MVAPICH", CAT_SW, B_HPCSTACK, 1, LY_MPI, 0, DEP(LY_OS), 102, 0, SWX_MVAPICH, 0},
  /* parallel file systems */
  {"Lustre", CAT_SW, B_IODATA, 0, LY_FS, 0, DEP(LY_OS), 100, 0, SWX_LUSTRE, 0},
  {"BeeGFS", CAT_SW, B_IODATA, 0, LY_FS, 0, DEP(LY_OS), 98, 0, SWX_BEEGFS, 0},
  {"Ceph", CAT_SW, B_IODATA, 1, LY_FS, 0, DEP(LY_OS), 85, 0, SWX_CEPH, 0},
  {"DAOS", CAT_SW, B_IODATA, 2, LY_FS, 0, DEP(LY_OS), 106, 0, SWX_DAOS, 0},
  /* schedulers (quality = utilisation %) */
  {"Slurm", CAT_SW, B_HPCSTACK, 0, LY_SCHED, 0, DEP(LY_OS), 90, 0, SWX_SLURM, 0},
  {"OpenPBS", CAT_SW, B_HPCSTACK, 0, LY_SCHED, 0, DEP(LY_OS), 85, 0, SWX_PBS, 0},
  {"Flux", CAT_SW, B_HPCSTACK, 2, LY_SCHED, 0, DEP(LY_OS), 92, 0, SWX_FLUX, 0},
  {"HTCondor", CAT_SW, B_HPCSTACK, 1, LY_SCHED, 0, DEP(LY_OS), 76, 0, SWX_CONDOR, 0},
  /* BLAS (quality = % of the peak HPL reaches through it) */
  {"OpenBLAS", CAT_SW, B_SCILIBS, 0, LY_BLAS, 0, DEP(LY_OS), 95, 0, SWX_OPENBLAS, 0},
  {"BLIS", CAT_SW, B_SCILIBS, 1, LY_BLAS, 0, DEP(LY_OS), 96, 0, SWX_BLIS, 0},
  {"Netlib ref. BLAS", CAT_SW, B_SCILIBS, 0, LY_BLAS, 0, DEP(LY_OS), 12, 0, SWX_REFBLAS, 0},
  /* scientific libraries (quality = rental demand %) */
  {"ScaLAPACK", CAT_SW, B_SCILIBS, 0, LY_SCILIB, 0, DEP(LY_MPI) | DEP(LY_BLAS), 110, 0, SWX_NONE, 0},
  {"FFTW", CAT_SW, B_SCILIBS, 0, LY_SCILIB, 0, DEP(LY_OS), 106, 0, SWX_NONE, 0},
  {"PETSc", CAT_SW, B_SCILIBS, 1, LY_SCILIB, 0, DEP(LY_MPI) | DEP(LY_BLAS), 112, 0, SWX_NONE, 0},
  {"HDF5", CAT_SW, B_SCILIBS, 1, LY_SCILIB, 0, DEP(LY_OS), 105, 0, SWX_NONE, 0},
  /* benchmarks */
  {"HPL", CAT_SW, B_SCILIBS, 0, LY_BENCH, 0, DEP(LY_MPI) | DEP(LY_BLAS), 100, 0, SWX_HPL, 0},
  {"HPCG", CAT_SW, B_SCILIBS, 1, LY_BENCH, 0, DEP(LY_MPI), 100, 0, SWX_HPCG, 0},
  /* user environment (quality = rental demand %) */
  {"Spack", CAT_SW, B_IODATA, 0, LY_ENV, 0, DEP(LY_OS), 110, 0, SWX_NONE, 0},
  {"EasyBuild", CAT_SW, B_IODATA, 0, LY_ENV, 0, DEP(LY_OS), 108, 0, SWX_NONE, 0},
  {"Apptainer", CAT_SW, B_IODATA, 1, LY_ENV, 0, DEP(LY_OS), 107, 0, SWX_APPTAINER, 0},
  {"Lmod", CAT_SW, B_IODATA, 0, LY_ENV, 0, DEP(LY_OS), 104, 0, SWX_NONE, 0},
};
const uint8_t on_item_count = (uint8_t)(sizeof(on_items) / sizeof(on_items[0]));

const City on_cities[CITY_COUNT] = {
  {"LISBON", "LISBOA HPC DAYS", ACC_CRED, 0, 6, 2027},
  {"MADRID", "MADRID COMPUTE", ACC_CAMBER, 1, 11, 2027},
  {"PARIS", "PARIS EXASCALE", ACC_CBLUE, 2, 6, 2028},
  {"BRUSSELS", "BRUSSELS CLUSTER", ACC_CPURPLE, 3, 11, 2028},
  {"AMSTERDAM", "AMSTERDAM FLOPS", ACC_CTEAL, 4, 6, 2029},
  {"COPENHAGEN", "NORDIC HPC WEEK", ACC_CBLUE, 5, 11, 2029},
  {"STOCKHOLM", "STOCKHOLM SCALE", ACC_CGREEN, 6, 6, 2030},
  {"HELSINKI", "HELSINKI HPC", ACC_CTEAL, 7, 11, 2030},
  {"WARSAW", "WARSAW PETAFEST", ACC_CRED, 8, 6, 2031},
  {"PRAGUE", "PRAGUE PARALLEL", ACC_CAMBER, 9, 11, 2031},
  {"VIENNA", "VIENNA VECTOR", ACC_CPURPLE, 10, 6, 2032},
  {"ROME", "ROMA SUPERCALCOLO", ACC_CRED, 11, 11, 2032},
  {"HAMBURG", "HAMBURG SUMMIT", ACC_CBLUE, 12, 6, 2033},
};

const char on_cat_name[CAT_COUNT][9] = {
  "RACK", "PSU", "COOLING", "BOARD", "CPU", "MEMORY", "GPU", "AI ACCEL",
  "FPGA", "NIC", "SWITCH", "STORAGE", "SOFTWARE"};
/* what a booth sells, for the "A:SHOP ..." hint; NIC and SWITCH share "Network" */
const char on_cat_kind_pool[] =
  "Racks\0Power\0Cooling\0Motherboards\0CPUs\0RAM\0GPUs\0AI accel\0"
  "FPGAs\0Network\0Network\0Storage\0Software";
const char on_slot_name[SL_COUNT][9] = {
  "RACK", "POWER", "BOARD", "COOLING", "CPU", "MEMORY", "ACCEL", "NIC",
  "SWITCH", "STORAGE"};
const char on_layer_name[LY_COUNT][9] = {
  "OS", "PROVISN", "RUNTIME", "FABRIC", "MPI", "FILESYS", "SCHEDULR",
  "BLAS", "SCI LIBS", "BENCH", "USER ENV"};

const char on_diag_pool[] =
  "" "\0"
  "" "\0"
  "No rack: nodes need rack space" "\0"
  "Buy a rack and place it first." "\0"
  "No power supply in the node" "\0"
  "Every node needs a PSU." "\0"
  "No motherboard" "\0"
  "The board holds CPU, RAM, GPUs." "\0"
  "No cooling: the node overheats" "\0"
  "Fit air or liquid cooling." "\0"
  "No CPU in the socket" "\0"
  "A node cannot boot without one." "\0"
  "No memory installed" "\0"
  "Fill the DIMM slots." "\0"
  "No operating system" "\0"
  "Nodes boot Linux: install an OS." "\0"
  "PSU too small for the node" "\0"
  "Node draws more watts than the PSU." "\0"
  "Cooling limit exceeded" "\0"
  "Thermal throttling: clocks drop." "\0"
  "Memory channels not all filled" "\0"
  "Fewer DIMMs than channels: slower." "\0"
  "Little memory per core" "\0"
  "HPL wants about 2 GB per core." "\0"
  "GPUs idle: no runtime installed" "\0"
  "Install the runtime for their API." "\0"
  "Runtime does not match the GPUs" "\0"
  "HIP needs ROCm, SYCL Level Zero." "\0"
  "No network adapter" "\0"
  "Nodes cannot join the cluster." "\0"
  "No switch: one node runs alone" "\0"
  "Multi-node jobs need a switch." "\0"
  "NIC and switch fabrics differ" "\0"
  "InfiniBand and Ethernet don't mix." "\0"
  "Switch slower than the NICs" "\0"
  "Links run at the switch speed." "\0"
  "Not enough switch ports" "\0"
  "Leaf-spine: more switches needed." "\0"
  "No MPI: nodes cannot cooperate" "\0"
  "Multi-node HPL needs MPI." "\0"
  "InfiniBand without UCX/libfabric" "\0"
  "MPI falls back to slow TCP." "\0"
  "MVAPICH is tuned for InfiniBand" "\0"
  "On Ethernet it loses speed." "\0"
  "No BLAS library" "\0"
  "HPL spends its time in DGEMM." "\0"
  "Reference BLAS is unoptimised" "\0"
  "Use OpenBLAS or BLIS: ~8x faster." "\0"
  "No HPL: no TOP500 submission" "\0"
  "The list ranks HPL Rmax only." "\0"
  "No scheduler: nobody can rent" "\0"
  "Install Slurm, PBS, Flux..." "\0"
  "No parallel file system" "\0"
  "Users can't stage data: rent x0.5" "\0"
  "File system has no storage" "\0"
  "Buy storage servers for it." "\0"
  "Rack power limit reached" "\0"
  "Air racks cap at 30 kW: go liquid." "\0"
  "AI accelerators: no FP64" "\0"
  "Rent for AI, but zero HPL Rmax." "\0"
  "No provisioning tool" "\0"
  "Big clusters lose uptime." "\0"
  "Network too slow for the node" "\0"
  "Fast nodes need fast links." "\0"
  "Host memory below GPU memory" "\0"
  "Fit at least as much RAM as HBM." "\0"
  "Cluster healthy" "\0"
  "All layers in place. Ship it!" "\0"
  "Not enough racks" "\0"
  "Nodes need rack units and kW." "\0"
  "RISC-V inside: open-ISA bonus" "\0"
  "Research grants raise the rent.";
const uint8_t on_diag_severity[DG_COUNT] = {
  0, 2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 2, 1, 2, 1, 1, 1, 1, 1,
  1, 1, 1, 1, 1, 1, 1, 0, 0, 1, 1, 0, 1, 0};

const char on_place_pool[] =
  "Installed." "\0"
  "" "\0"
  "That part does not go here." "\0"
  "Check the slot type." "\0"
  "Place a rack first." "\0"
  "Everything mounts in the rack." "\0"
  "Install the motherboard first." "\0"
  "It hosts this component." "\0"
  "Install a CPU first." "\0"
  "Accelerators need a host CPU." "\0"
  "Install a network adapter first." "\0"
  "Switches link the NICs." "\0"
  "Install a switch first." "\0"
  "Storage serves the network." "\0"
  "Wrong CPU socket for this board." "\0"
  "Socket types must match." "\0"
  "Wrong memory type for this board." "\0"
  "DDR4 and DDR5 are not compatible." "\0"
  "This board has no PCIe x16 slot." "\0"
  "Pick a GPU-ready board." "\0"
  "Fabric differs from the NICs." "\0"
  "Ethernet vs InfiniBand." "\0"
  "Install an operating system first." "\0"
  "Everything runs on the OS." "\0"
  "Install an MPI library first." "\0"
  "This package is built on MPI." "\0"
  "Install a BLAS library first." "\0"
  "This package calls BLAS." "\0"
  "Needs MPI and BLAS first." "\0"
  "HPL = MPI + BLAS DGEMM.";

const char on_tip_pool[] =
  "RISC-V is an open instruction set:" "\0"
  "anyone may build a CPU for it. Open" "\0"
  "ISA machines earn research grants:" "\0"
  "RISC-V parts boost your rent." "\0"
  "Rpeak = cores x GHz x FLOPs/cycle." "\0"
  "AVX-512 with 2 FMA units does 32" "\0"
  "double-precision FLOPs per cycle" "\0"
  "per core." "\0"
  "TOP500 ranks the HPL benchmark" "\0"
  "result (Rmax), not the peak." "\0"
  "Rmax/Rpeak is the HPL efficiency:" "\0"
  "GPUs reach 65-80%." "\0"
  "Green500 sorts TOP500 systems" "\0"
  "by GFLOPS per watt during HPL." "\0"
  "Liquid cooling lowers PUE and" "\0"
  "lets chips run without throttling." "\0"
  "AI accelerators shine in BF16," "\0"
  "but HPL needs FP64. A cluster" "\0"
  "of NPUs earns rent from AI users" "\0"
  "yet scores zero on the TOP500." "\0"
  "Fill every memory channel:" "\0"
  "a CPU with 12 channels and 6" "\0"
  "DIMMs gets half its bandwidth." "\0"
  "HPCG feels it the most." "\0"
  "InfiniBand with UCX gives MPI" "\0"
  "low latency and RDMA. Without" "\0"
  "UCX or libfabric, MPI falls" "\0"
  "back to TCP and loses speed." "\0"
  "Slurm schedules jobs on most" "\0"
  "TOP500 systems. Without a" "\0"
  "scheduler, nobody can rent" "\0"
  "your nodes." "\0"
  "Lustre, BeeGFS and DAOS are" "\0"
  "parallel file systems: many" "\0"
  "servers stripe one file. They" "\0"
  "need storage servers." "\0"
  "HPL solves a dense linear system" "\0"
  "with LU factorisation. Nearly all" "\0"
  "of its time is DGEMM in BLAS:" "\0"
  "OpenBLAS or BLIS, not netlib." "\0"
  "ROCm runs HIP code, Level Zero" "\0"
  "runs SYCL (oneAPI). A GPU with" "\0"
  "the wrong runtime just sits" "\0"
  "idle in the node." "\0"
  "Spack and EasyBuild build the" "\0"
  "scientific software stack." "\0"
  "Users love them: more users," "\0"
  "more rental income." "\0"
  "A fat tree needs leaf and spine" "\0"
  "switches once nodes outnumber" "\0"
  "the ports. Half the leaf ports" "\0"
  "go up to the spine." "\0"
  "Power drawn = DC load / PSU" "\0"
  "efficiency. Titanium PSUs waste" "\0"
  "only 4% as heat." "\0"
  "" "\0"
  "Air cooling tops out near 30 kW" "\0"
  "per rack. Direct liquid cooling" "\0"
  "and immersion let you pack" "\0"
  "dense GPU nodes." "\0"
  "Special offers flash on booth" "\0"
  "banners. Look for the arrow at" "\0"
  "the edge of the screen and" "\0"
  "run before rivals buy it all." "\0"
  "Old hardware gets cheaper when" "\0"
  "a new generation launches, but" "\0"
  "it also wastes more power" "\0"
  "per FLOP.";
const uint8_t on_tip_count = 17;

const char on_faction_name[FACTION_COUNT][16] = {"", "HARDWARE EMPIRE", "THE CLOUD CO.", "skAInet", "ACIDGREEN CORP."};
/* the CEOs: two he-bosses, two she-bosses */
const char on_boss_name[FACTION_COUNT][16] = {"", "THE EMPEROR", "CLOUD BARONESS", "THE OVERMIND", "SOLE SUPPLIER"};
const uint8_t on_boss_she[FACTION_COUNT] = {0, 0, 1, 1, 0};
/* what each rival booth says, and what an HPC engineer should hear */
const char on_evil_pool[] =
  "" "\0"
  "" "\0"
  "" "\0"
  "" "\0"
  "\"Our closed stack: one vendor, one bill!\"" "\0"
  "Closed firmware and drivers mean you" "\0"
  "can't fix, port or audit your system." "\0"
  "Open standards keep you free to choose." "\0"
  "\"Why own a cluster? Rent ours forever!\"" "\0"
  "Cloud suits bursty work; a busy machine" "\0"
  "is cheaper on premises. Do the maths:" "\0"
  "cost per node-hour at your utilisation." "\0"
  "\"AI chips should cost a fortune. Ours!\"" "\0"
  "Scarcity pricing hurts science. Mix" "\0"
  "CPUs, GPUs, FPGAs; portable code (MPI," "\0"
  "SYCL, HIP) lets you buy what's fair." "\0"
  "\"Only OUR newest parts will do. Pay up!\"" "\0"
  "A single supplier sets the price. Last" "\0"
  "year's parts often give more FLOPS per" "\0"
  "euro: compare GF/W and GF/EUR first.";

const char on_retro_name[RETRO_COUNT][14] = {
  "RAINBOW 48K", "BREADBIN 64", "CHECKER 500", "MIDI 520", "POCKET BRICK", "DUAL SCREEN", "COMPACT 128",
  "PRG32 PAD"};
const char on_retro_info[RETRO_COUNT][36] = {
  "Rubber keys and BASIC at boot", "64K and a legendary sound chip", "Custom chips, real multitasking",
  "MIDI ports: the studio favourite", "Four shades of green, on the go", "Two screens, one of them touch",
  "1984: a mouse and windows for all",   "RISC-V: learn, code and play!"};
