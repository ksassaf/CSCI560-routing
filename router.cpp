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

// One line of the interface configuration file.
struct Interface {
    std::string name;
    uint32_t ip;        // the router's own address on this interface
    int prefixLen;      // the netmask length
};

// Turn a prefix length into a mask (ex: 24 becomes 0xFFFFFF00)
uint32_t prefixToMask(int prefixLen) {
    if (prefixLen == 0) return 0;
    return 0xFFFFFFFFu << (32 - prefixLen);
}

// Read the interface file and return one Interface per valid line.
std::vector<Interface> readInterfaces(const std::string &filename) {
    std::vector<Interface> interfaces;
    std::ifstream file(filename);
    if (!file) {
        std::cerr << "Cannot open " << filename << std::endl;
        std::exit(1);
    }

    const std::regex pattern(R"(\s*([a-zA-Z0-9]+)\s+(\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3})/(\d{1,2})\s*)"); //from suggestions PDF

    std::string line;
    while (std::getline(file, line)) {
        size_t first = line.find_first_not_of(" \t\r");
        if (first == std::string::npos || line[first] == '#') continue;

        std::smatch m;
        if (std::regex_match(line, m, pattern)) {
            interfaces.push_back({m[1].str(), ipToInt(m[2].str()), std::stoi(m[3].str())});
        }
    }
    return interfaces;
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
    
    std::vector<Interface> interfaces = readInterfaces(configFile);
    for (const Interface &i : interfaces) {
        std::cerr << i.name << " " << intToIp(i.ip) << "/" << i.prefixLen
                << " mask=" << intToIp(prefixToMask(i.prefixLen)) << std::endl;
    }

    return 0;
}