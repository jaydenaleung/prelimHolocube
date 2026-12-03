// C++ exceptions in the simulator.
//
// Sketches compile with -fexceptions like on the ESP32, so try / catch / throw are accepted. But WebAssembly exception
// handling is not available in this toolchain, so a catch block can never run: every throw ends the firmware, and the
// simulator reports the exception's type and what(). (On the ESP32 a matching catch would handle it; an uncaught
// exception aborts there too.) libc++abi's own exception code needs a stack unwinder, so this file replaces it.
//
// Compiled with -frtti (see tools/compiler.js) so it can tell whether the thrown object is a std::exception.
#include "Arduino.h"
#include <exception>
#include <typeinfo>
#include <cxxabi.h>
#include "private_typeinfo.h"   // libc++abi: __shim_type_info::can_catch

extern "C" {
HC_IMPORT(hc_cxx_throw) void hc_cxx_throw(const char *type, const char *what);

void *__cxa_allocate_exception(size_t size) throw() {
  void *p = calloc(1, size ? size : 1);
  if (!p) std::terminate();
  return p;
}
void __cxa_free_exception(void *p) throw() { free(p); }

void __cxa_throw(void *obj, std::type_info *tinfo, void (*)(void *)) {
  const char *type = tinfo ? tinfo->name() : "?";
  int status = 1;
  char *demangled = tinfo ? abi::__cxa_demangle(type, nullptr, nullptr, &status) : nullptr;
  const char *what = "";
  void *adjusted = obj;
  const auto *base = static_cast<const __cxxabiv1::__shim_type_info *>(&typeid(std::exception));
  if (tinfo && base->can_catch(static_cast<const __cxxabiv1::__shim_type_info *>(tinfo), adjusted))
    what = static_cast<std::exception *>(adjusted)->what();
  hc_cxx_throw(status == 0 && demangled ? demangled : type, what ? what : "");
  abort();   // not reached: the host stops the firmware
}

void __cxa_rethrow() { hc_cxx_throw("(rethrow)", ""); abort(); }
void __cxa_rethrow_primary_exception(void *) { hc_cxx_throw("(std::rethrow_exception)", ""); abort(); }
void *__cxa_begin_catch(void *p) throw() { return p; }        // catch blocks never run (see above)
void __cxa_end_catch() {}
void *__cxa_get_exception_ptr(void *p) throw() { return p; }
std::type_info *__cxa_current_exception_type() { return nullptr; }
void *__cxa_current_primary_exception() throw() { return nullptr; }
void __cxa_increment_exception_refcount(void *) throw() {}
void __cxa_decrement_exception_refcount(void *) throw() {}
unsigned int __cxa_uncaught_exceptions() throw() { return 0; }
bool __cxa_uncaught_exception() throw() { return false; }
// std::make_exception_ptr: the object is never thrown in the simulator, so no exception header is needed
__cxxabiv1::__cxa_exception *__cxa_init_primary_exception(void *obj, std::type_info *, void (*)(void *)) throw() {
  return static_cast<__cxxabiv1::__cxa_exception *>(obj);
}
}

// libc++abi's default terminate handler asks these about the exception currently being handled. In the simulator no
// exception is ever caught, so there never is one; they exist only so the handler links.
struct _Unwind_Exception;
namespace __cxxabiv1 {
uint64_t __getExceptionClass(const _Unwind_Exception *) { return 0; }
bool __isOurExceptionClass(const _Unwind_Exception *) { return false; }
}
