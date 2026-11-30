#include "tests/template_checks.h"
#include "src/templates/module/cassette_shell.h"

/// The assemblies of the module template: every piece goes in without a clash, nothing locked, every solid closed.
int main() {

    check_template(wood_module::CassetteShell(), 15);

    std::cout << "module_assembly: passed" << std::endl;
    return 0;
}
