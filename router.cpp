#include <iostream>
#include <string>
#include <unistd.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <vector>

#include "logging.h"

//Convert dotted decimal IP addr into a 32-bit number.
uint32_t ipToInt(const std::string &text) {
    unsigned int a, b, c, d;
    std::sscanf(text.c_str(), "%u.%u.%u.%u", &a, &b, &c, &d); //parses string into the 4 ints
    return (a << 24) | (b << 16) | (c << 8) | d; //shifts the bits for each int into their correct position and combines into one number
}

//Convert a 32-bit number back into dotted decimal IP addr
std::string intToIp(uint32_t ip) {
    //isolates each of the 4 numbers, shifts bits, and reassembles with the dots into string
    return std::to_string((ip >> 24) & 0xFF) + "." +
           std::to_string((ip >> 16) & 0xFF) + "." +
           std::to_string((ip >> 8) & 0xFF) + "." +
           std::to_string(ip & 0xFF);
}

//One line of the interface configuration file.
struct Interface {
    std::string name;
    uint32_t ip;        //the router's own address on this interface
    int prefixLen;      //the netmask length
};

//Turn a prefix length into a mask (ex: 24 becomes 0xFFFFFF00)
uint32_t prefixToMask(int prefixLen) {
    if (prefixLen == 0) return 0;
    return 0xFFFFFFFFu << (32 - prefixLen);
}

//Read the interface file and return one Interface per valid line.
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
            TRACE << "Parsed interface " << m[1].str() << " " << m[2].str()
                  << "/" << m[3].str() << ENDL;
        } else {
            WARNING << "Ignoring unparseable line in " << filename << ": " << line << ENDL;
        }
    }
    return interfaces;
}

//One entry in the routing table, either local or remote
struct Route {
    uint32_t network;       //network address (already masked)
    int prefixLen;          //netmask length
    uint32_t nextHop;       //next-hop router (for remote routes)
    std::string ifaceName;  //interface name (for local routes)
    bool isLocal;           //if directly attached to the router
};

class RoutingTable {
public:
    //Append a route to the table
    void addRoute(const Route &route) {
        routes.push_back(route);
    }

    //Return the matching route with the longest prefix (nullptr if no match)
    const Route *selectRoute(uint32_t ip, bool localOnly = false) const { //const so the function doesn't change the table
        const Route *best = nullptr;
        for (const Route &r : routes) {
            if (localOnly && !r.isLocal) continue; //if this route is remote and we want local, skips the check
            uint32_t mask = prefixToMask(r.prefixLen);
            if ((ip & mask) == r.network) { //tests is ip is in the route's subnet
                if (best == nullptr || r.prefixLen > best->prefixLen) { //only if first match or prefix is longer
                    best = &r;
                }
            }
        }
        return best;
    }

    //Print every route for debugging.
    void dump() const {
        for (const Route &r : routes) {
            std::cerr << intToIp(r.network) << "/" << r.prefixLen;
            if (r.isLocal) {
                std::cerr << " local " << r.ifaceName;
            } else {
                std::cerr << " via " << intToIp(r.nextHop);
            }
            std::cerr << std::endl;
        }
    }

private:
    std::vector<Route> routes;
};

//Add a local route to the table for each interface.
void addLocalRoutes(RoutingTable &table, const std::vector<Interface> &interfaces) {
    for (const Interface &i : interfaces) {
        Route r;
        r.network = i.ip & prefixToMask(i.prefixLen);   //turns router's addr into its subnet's addr
        r.prefixLen = i.prefixLen;
        r.nextHop = 0;                                  //placeholder
        r.ifaceName = i.name;
        r.isLocal = true;
        table.addRoute(r);
    }
}

//Read the route table file and add each valid line to the table as a remote route.
void readRoutes(const std::string &filename, RoutingTable &table) {
    std::ifstream file(filename);
    if (!file) {
        std::cerr << "Cannot open " << filename << std::endl;
        std::exit(1);
    }

    const std::regex pattern(
        R"(\s*(\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3})/(\d{1,2})\s+(\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3})\s*)");

    std::string line;
    while (std::getline(file, line)) {
        size_t first = line.find_first_not_of(" \t\r");
        if (first == std::string::npos || line[first] == '#') continue;

        std::smatch m;
        if (std::regex_match(line, m, pattern)) {
            Route r;
            r.prefixLen = std::stoi(m[2].str());
            r.network = ipToInt(m[1].str()) & prefixToMask(r.prefixLen);
            r.nextHop = ipToInt(m[3].str());
            r.ifaceName = "";
            r.isLocal = false;
            table.addRoute(r);
            TRACE << "Parsed route " << m[1].str() << "/" << m[2].str()
                  << " via " << m[3].str() << ENDL;
        } else {
            WARNING << "Ignoring unparseable line in " << filename << ": " << line << ENDL;
        }
    }
}

//Build the output line for one destination address.
std::string routeDestination(const RoutingTable &table, const std::string &destText) {
    uint32_t dest = ipToInt(destText);
    const Route *route = table.selectRoute(dest);
    if (route == nullptr) {
        DEBUG << "No route for " << destText << ENDL;
        return destText + ": unreachable";
    }
    DEBUG << "Destination " << destText << " matched " << intToIp(route->network)
          << "/" << route->prefixLen << (route->isLocal ? " (local)" : " (remote)") << ENDL;
    
    if (route->isLocal) {
        return destText + ": " + route->ifaceName + " -> " + destText;
    }
    const Route *out = table.selectRoute(route->nextHop, true);
    if (out == nullptr) {
        return destText + ": unreachable";
    }
    return destText + ": " + out->ifaceName + " -> " + intToIp(route->nextHop);
}

int main(int argc, char *argv[]) {
    std::string configFile;
    std::string routeFile;
    std::string inputFile;
    std::string outputFile;
    LOG_LEVEL = 4;

    int opt;
    while ((opt = getopt(argc, argv, "c:r:i:o:d:")) != -1) {
        switch (opt) {
            case 'c': configFile = optarg; break;
            case 'r': routeFile = optarg; break;
            case 'i': inputFile = optarg; break;
            case 'o': outputFile = optarg; break;
            case 'd': {
                int level = std::stoi(optarg);
                if (level < 0 || level > 6) {
                    std::cerr << "Error: -d must be between 0 and 6" << std::endl;
                    return 1;
                }
                LOG_LEVEL = level;
                break;
            }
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

    std::vector<Interface> interfaces = readInterfaces(configFile);
    RoutingTable table;
    addLocalRoutes(table, interfaces);
    readRoutes(routeFile, table);

    std::ifstream inFile;
    std::ofstream outFile;
    std::istream *in = &std::cin;
    std::ostream *out = &std::cout;

    if (!inputFile.empty()) {
        inFile.open(inputFile);
        if (!inFile) {
            std::cerr << "Cannot open " << inputFile << std::endl;
            return 1;
        }
        in = &inFile;
    }
    if (!outputFile.empty()) {
        outFile.open(outputFile);
        if (!outFile) {
            std::cerr << "Cannot open " << outputFile << std::endl;
            return 1;
        }
        out = &outFile;
    }

    std::string line;
    while (std::getline(*in, line)) {
        size_t first = line.find_first_not_of(" \t\r");
        if (first == std::string::npos || line[first] == '#') continue;
        size_t last = line.find_last_not_of(" \t\r");
        std::string dest = line.substr(first, last - first + 1);
        *out << routeDestination(table, dest) << std::endl;
    }
    return 0;
}