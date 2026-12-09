/* main.c - laptop runner.
 *
 * Build and run (from the kit folder):
 *     gcc -O2 -o matmul laptop/main.c -I.
 *     ./matmul > results_laptop_O2.csv
 * Build again with -O0 and -O3 to compare compiler settings.
 */
#include "run.h"

int main(void)
{
    run_all("laptop");
    return 0;
}
