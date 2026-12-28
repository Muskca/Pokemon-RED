#include "citra_qt/pokelink_qt.h"
#include "tests.h"
#include <iostream>
int main(){
    using namespace PokeLink;
    auto dir=fs::temp_directory_path()/("PL-test-"+stamp());
    tests(dir,qtHash);
    fs::remove_all(dir);
    std::cout<<"OK: SHA-256, rutas, bloqueo, copia, restauracion, copia previa, corrupcion, otra ROM, renombrado\n";
}
