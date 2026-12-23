// Le parti di MSVCRT con nomi C++ di MSVC: una copia per modulo, come la
// libreria di import su Windows. Compilato con tools/nolfcc.
extern "C" { void* nolf_crt_alloc(unsigned int n); void nolf_crt_free(void* p); }
__attribute__((weak)) void* operator new(unsigned int n) { return nolf_crt_alloc(n); }
__attribute__((weak)) void operator delete(void* p) throw() { nolf_crt_free(p); }
__attribute__((weak)) void* operator new[](unsigned int n) { return operator new(n); }
__attribute__((weak)) void operator delete[](void* p) throw() { operator delete(p); }
