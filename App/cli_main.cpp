#include <cstdio>
int main(int argc, char** argv) {
    std::printf("minigit: no command given\n");
    return argc > 1 ? 0 : 1;
}
