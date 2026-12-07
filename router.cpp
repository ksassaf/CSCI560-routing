#include <iostream>
#include <string>
#include <unistd.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <vector>

// Convert dotted decimal IP addr into a 32-bit number.
uint32_t ipToInt(const std::string &text) {
    unsigned int a, b, c, d;
    std::sscanf(text.c_str(), "%u.%u.%u.%u", &a, &b, &c, &d); //parses string into the 4 ints
    return (a << 24) | (b << 16) | (c << 8) | d; //shifts the bits for each int into their correct position and combines into one number
}

// Convert a 32-bit number back into dotted decimal IP addr
std::string intToIp(uint32_t ip) {
    //isolates each of the 4 numbers, shifts bits, and reassembles with the dots into string
    return std::to_string((ip >> 24) & 0xFF) + "." +
           std::to_string((ip >> 16) & 0xFF) + "." +
           std::to_string((ip >> 8) & 0xFF) + "." +
           std::to_string(ip & 0xFF);
}

int main(int argc, char *argv[]) {
    std::string configFile;
    std::string routeFile;
    std::string inputFile;
    std::string outputFile;
    int debugLevel = 4;

    int opt;
    while ((opt = getopt(argc, argv, "c:r:i:o:d:")) != -1) {
        switch (opt) {
            case 'c': configFile = optarg; break;
            case 'r': routeFile = optarg; break;
            case 'i': inputFile = optarg; break;
            case 'o': outputFile = optarg; break;
            case 'd': debugLevel = std::stoi(optarg); break;
            default:
                std::cerr << "Usage: router -c <config> -r <routes> "
                          << "[-i <input>] [-o <output>] [-d <level>]" << std::endl;
                return 1;
        }
    }

    if (configFile.empty() || routeFile.empty()) { //makes sure the -c and -r flags are included
        std::cerr << "Error: -c and -r are required" << std::endl;
        return 1;
    }

    std::cerr << "config=" << configFile << " routes=" << routeFile
              << " input=" << inputFile << " output=" << outputFile
              << " debug=" << debugLevel << std::endl;
    
    std::cerr << intToIp(ipToInt("138.67.1.2")) << " " << ipToInt("138.67.1.2") << std::endl;

    return 0;
}