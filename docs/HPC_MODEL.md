# The cluster model

Overclocking Nerds is a game, but its cluster is built and scored the way a
real one is. Everything below lives in `src/hpc.c` (32-bit integer
arithmetic only, no floating point, no libgcc) and is checked by
`tools/host_test.c model`.

## Build order

Hardware goes in bottom-up. The builder refuses a part whose prerequisite is
missing, and the message says why:

| Slot | Needs | Refused when |
|---|---|---|
| RACK | — | — |
| PSU, BOARD | a rack | no rack |
| COOL, NIC | a board | no board |
| CPU | a board | socket differs from the board's |
| RAM | a board | DDR type differs from the board's |
| ACCEL | board and CPU | board has no PCIe slots |
| SWITCH | a NIC | fabric differs (InfiniBand vs Ethernet) |
| STORAGE | a switch | no switch |

Software goes in on top of an OS. A package that needs MPI and/or BLAS
(ScaLAPACK, PETSc, HPL, HPCG, …) is refused until they are installed.

| Layer | Real open-source projects |
|---|---|
| OS | Rocky Linux, AlmaLinux, Debian, Ubuntu Server, openSUSE Leap |
| Provisioning | Warewulf, xCAT |
| Accelerator runtime | ROCm (HIP), oneAPI Level Zero (SYCL), OpenXLA, PoCL (OpenCL) |
| Fabric | UCX, libfabric (OFI) |
| MPI | Open MPI, MPICH, MVAPICH |
| File system | Lustre, BeeGFS, Ceph, DAOS |
| Scheduler | Slurm, OpenPBS, Flux, HTCondor |
| BLAS | OpenBLAS, BLIS, Netlib reference BLAS |
| Scientific libraries | ScaLAPACK, FFTW, PETSc, HDF5 |
| Benchmark | HPL, HPCG |
| User environment | Spack, EasyBuild, Apptainer, Lmod |

## One node

* **Rpeak** = sockets × cores × clock × FP64 FLOPs/cycle, plus the
  accelerators' FP64. NPUs have no FP64: they earn AI rental money but add
  nothing to HPL.
* An accelerator only counts when the runtime of its programming API is
  installed (HIP → ROCm, SYCL → Level Zero, OpenCL → PoCL, XLA → OpenXLA).
* **Power**: the DC load (board, CPUs, DIMMs, accelerators, NICs, cooling)
  divided by the PSU efficiency. A load above the PSU rating means the node
  does not POST. Above the cooler's capacity the node throttles.
* **CPU HPL efficiency** = 86 % × BLAS quality × memory channels filled ×
  memory per core (2 GB per core or less loses up to 35 %). Without BLAS,
  HPL does not run at all; the Netlib reference BLAS is slow on purpose.
* **Accelerator efficiency** is 74 %, or 66 % when host memory is smaller
  than the accelerators' HBM. When accelerators work, the host CPUs mostly
  feed them (half their HPL).

## Many nodes

* **Racks** hold nodes by rack units and by power per rack (air cooling
  caps a rack at 30 kW). The report says which limit applies.
* **Network**: more than one node needs NICs, a switch of the same fabric
  and MPI. Two or more switches form a leaf-spine fat tree; ports are shared
  with the storage nodes. A switch slower than the NICs, or links below
  about 2 Gb/s per TFLOP/s, slow HPL down.
* **Scaling loss** grows with log2(nodes): InfiniBand loses little with UCX
  and a lot without it; fast Ethernet is better with a fabric library; MVAPICH
  is tuned for InfiniBand and slower on Ethernet.
* **Rmax** = nodes × node HPL × network factor. **Green500** = Rmax / power.
  PUE (from the cooling) only changes the electricity bill.

## The lists

The TOP500 reference curve starts from the June 2027 list (#1 at 2.4
EFLOP/s, #500 at 3.6 PFLOP/s) and grows 11 % a list; the Green500 curve
grows 6 % a list. There are 13 expos, one list each, from Lisbon (June 2027)
to Hamburg (June 2033).

## Renting

A scheduler lets users rent the machine: 10 cents per FP64 TFLOP/s-hour
and 0.3 cents per AI TFLOP/s-hour (0.4 with Apptainer), times the
utilisation the scheduler reaches. A parallel file system, scientific
libraries and user-environment tools raise utilisation. Electricity costs
20 cents per kWh.

## RISC-V bonus

Open-hardware research programmes fund time on open-ISA machines. A RISC-V
CPU adds 15 % to rental income, with +5 % for its board, +10 % for a
same-brand RISC-V vector accelerator, +5 % for a same-brand RISC-V DPU and
+5 % for a full open stack (OS, MPI and BLAS).

## The market and the rivals

Prices move with the market, flash sales come and go, and each expo has more
and newer parts. The rival companies make parts scarce and dear but never
unobtainable: a vendor keeps 4 units back from rival agents, and the first
part of each category on a shelf is never sold out when a hall opens.
Teaching a rival's CEO frees the hall: the Hardware Empire reopens the
community booths, the Cloud Co. releases its hoard, skAInet and AcidGreen
Corp. stop inflating accelerators and the newest parts.
