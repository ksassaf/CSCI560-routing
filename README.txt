Katie Schneider Assaf
CSCI 560 OL

To build: run "make"

To run: run "./router -c <interface config file> -r <route table> [-i <input file>] [-o <output file>] [-d <0-6>]"
-c  interface configuration file (required)
-r  route table file (required)
-i  input file of destination addresses, one per line (default is stdin)
-o  output file for the results (default is stdout)
-d  debug level between 0-6, (default is 4, 5 prints DEBUG messages, 6 prints TRACE messages)