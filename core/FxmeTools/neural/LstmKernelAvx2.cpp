// LstmKernel.inl for x86 CPUs with AVX2 and FMA: compiled for them (core/CMakeLists.txt), called only on them (LstmTrainer.cpp).
// SPDX-License-Identifier: LGPL-3.0-or-later
#include <FxmeTools/neural/LstmKernel.h>
#if defined (__AVX2__)
 #include <immintrin.h>
 #define LSTM_KERNEL lstmAvx2
 #include <FxmeTools/neural/LstmKernel.inl>
 namespace fxme::neural::lstmAvx2 { bool isBuilt() noexcept { return true; } }
#else       // an ARM slice, or built without the flag
 namespace fxme::neural::lstmAvx2
 {
     bool isBuilt() noexcept { return false; }
     void run (LstmKernelJob& job) noexcept { lstmGeneric::run (job); }
     void step (const LstmStepJob& job) noexcept { lstmGeneric::step (job); }
 }
#endif
