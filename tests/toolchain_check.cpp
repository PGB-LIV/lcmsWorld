// Confirms the command-line C++ build used by the plan's unit tests works.
#include <cstdio>
#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"
int main() {
    glm::dmat4 p = glm::perspective(0.8, 16.0 / 9.0, 0.01, 100.0);
    std::printf("toolchain ok %.3f\n", p[0][0]);
    return 0;
}
