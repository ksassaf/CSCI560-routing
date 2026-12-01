// **************************************************************************************
// * webServer (webServer.cpp)
// * - Implements a very limited subset of HTTP/1.0, use -v to enable verbose debugging output.
// * - Port number 1701 is the default, if in use random number is selected.
// *
// * - GET requests are processed, all other metods result in 400.
// *     All header gracefully ignored
// *     Files will only be served from cwd and must have format file\d.html or image\d.jpg
// *
// * - Response to a valid get for a legal filename
// *     status line (i.e., response method)
// *     Cotent-Length:
// *     Content-Type:
// *     \r\n
// *     requested file.
// *
// * - Response to a GET that contains a filename that does not exist or is not allowed
// *     statu line w/code 404 (not found)
// *
// * - CSCI 471 - All other requests return 400
// * - CSCI 598 - HEAD and POST must also be processed.
// *
// * - Program is terminated with SIGINT (ctrl-C)
// **************************************************************************************
#include "webServer.h"
#include <signal.h>


// **************************************************************************************
// * Signal Handler.
// * - Display the signal and exit (returning 0 to OS indicating normal shutdown)
// * - Optional for 471, required for 598
// **************************************************************************************
void sig_handler(int signo) {
  DEBUG << "Caught signal #" << signo << ENDL;
  DEBUG << "Closing file descriptors 3-31." << ENDL;
  closefrom(3);
  exit(0);
}

//returns length of body
long getContentLength(const std::string &header) {
  std::string lower = header;
  for (char &c : lower) {
    c = tolower(static_cast<unsigned char>(c));
  }
  size_t pos = lower.find("\r\ncontent-length:");
  if (pos == std::string::npos) { // no content-length
    return -1;
  }
  pos += 17;                      // length of "\r\ncontent-length:"
  try {
    return std::stol(header.substr(pos));
  } catch (...) {
    return -1;                       // not a valid number
  }
}

// **************************************************************************************
// * processRequest,
//   - Return HTTP code to be sent back
//   - Set filename if appropriate. Filename syntax is valided but existance is not verified.
// **************************************************************************************
int readHeader(int sockFd,std::string &filename, std::string &method, std::string &body, long &contentLength) {
  std::string header;
  char buf[10];
  int httpCode = 400; //default code

  while(true) {
    int n = read(sockFd, buf, sizeof(buf)); //number of bytes read
    if (n <= 0) {
      break;      
    }
    header.append(buf, n);
    size_t headerEnd = header.find("\r\n\r\n");
    if (headerEnd != std::string::npos) {
      body = header.substr(headerEnd + 4);   // bytes already read past the header
      header.erase(headerEnd + 4);           // keep only the header itself
      break;
    }  
  }

  contentLength = getContentLength(header);

  size_t endOf1stLine = header.find("\r\n");
  std::string firstLine = header.substr(0,endOf1stLine);
  DEBUG << "First line: " << firstLine << ENDL;

  size_t firstSpace = firstLine.find(" ");
  if (firstSpace != std::string::npos) {
    method = firstLine.substr(0, firstSpace);

    if (method == "GET" || method == "HEAD" || method == "POST") {
      std::string restOfLine = firstLine.substr(firstSpace + 1);
      size_t secondSpace = restOfLine.find(" ");
      std::string potentialFilename = restOfLine.substr(0, secondSpace);
      if (potentialFilename.compare(0, 1, "/") == 0){
        potentialFilename = potentialFilename.substr(1);

        static const std::regex allowed("(file[0-9]\\.html|image[0-9]\\.jpg)");
        if (std::regex_match(potentialFilename, allowed)) {
          filename = potentialFilename;
          httpCode = 200;
        } else {
          httpCode = 404;
        }
      }
    }
  }

  DEBUG << header << ENDL;
  return httpCode;
}


// **************************************************************************
// * Send one line (including the line terminator <LF><CR>)
// * - Assumes the terminator is not included, so it is appended.
// **************************************************************************
void sendLine(int socketFd, std::string &stringToSend) {
  std::string out = stringToSend + "\r\n";
  write(socketFd, out.data(), out.size());
  return;
}

// **************************************************************************
// * Send the entire 404 response, header and body.
// **************************************************************************
void send404(int sockFd) {
  std::string body =
      "<html><head><title>File Not Found</title></head>"
      "<body><p>The requested file was not found.</p></body></html>";
  std::string status = "HTTP/1.0 404 Not Found";
  std::string type = "Content-Type: text/html";
  std::string length = "Content-Length: " + std::to_string(body.size() + 2);
  std::string empty = "";

  sendLine(sockFd, status);
  sendLine(sockFd, type);
  sendLine(sockFd, length);
  sendLine(sockFd, empty);
  sendLine(sockFd, body);
}

// **************************************************************************
// * Send the entire 400 response, header and body.
// **************************************************************************
void send400(int sockFd) {
  std::string status = "HTTP/1.0 400 Bad Request";
  std::string empty = "";

  sendLine(sockFd, status);
  sendLine(sockFd, empty);
}

// **************************************************************************************
// * sendHeader (added for HEAD)
// * -- Send a header back to the browser.
// **************************************************************************************
bool sendHeader(int sockFd,std::string filename) {
  std::string path = "data/" + filename;
  struct stat st;
  if (stat(path.c_str(), &st) != 0) {
    send404(sockFd);
    return false;
  }

  std::string type = "text/html";
  if (filename.compare(filename.find(".") + 1, 3, "jpg") == 0) {
    type = "image/jpeg";
  }
  
  std::string status = "HTTP/1.0 200 OK";
  type = "Content-Type: " + type;
  std::string length = "Content-Length: " + std::to_string(st.st_size);
  std::string empty = "";
  sendLine(sockFd, status);
  sendLine(sockFd, type);
  sendLine(sockFd, length);
  sendLine(sockFd, empty);

  return true;
}

// **************************************************************************************
// * sendFile
// * -- Send a file back to the browser.
// **************************************************************************************
void sendFile(int sockFd,std::string filename) {
  std::string path = "data/" + filename;
  struct stat st;
  if (stat(path.c_str(), &st) != 0) {
    send404(sockFd);
    return;
  }

  int file = open(path.c_str(), O_RDONLY);
  if (file == -1) {
    send404(sockFd);
    return;
  }
  
  if (!sendHeader(sockFd, filename)) {
    close(file);
    return;
  }

  char *buf = new char[10];
  off_t bytesSent = 0;
  while (bytesSent != st.st_size) {
    bzero(buf, 10); //memset instead?
    ssize_t n = read(file, buf, 10);
    if (n <= 0) break;
    write(sockFd, buf, n);
    bytesSent += n;
  }
  delete[] buf;
  close(file);
}

//reads body for POST requests
bool readBody(int sockFd, std::string &body, long contentLength) {
  if (contentLength < 0) {
    return false;
  }
  char buf[10];
  while (static_cast<long>(body.size()) < contentLength) {
    long remaining = contentLength - static_cast<long>(body.size());
    size_t toRead = (remaining < 10) ? remaining : 10;
    ssize_t n = read(sockFd, buf, toRead);
    if (n <= 0) {
      return false;
    }
    body.append(buf, n);
  }
  body.resize(contentLength);   // drop any extra bytes the client sent past the length
  return true;
}

//saving the file for POST requests
void savePost(int sockFd, std::string filename, const std::string &body) { //reference to body
  std::string path = "data/" + filename;
  struct stat st;
  bool existed = (stat(path.c_str(), &st) == 0); //0 if file exists already

  //write only, creates file if it doesn't exist, and deletes prev file if it does
  int file = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644); //owner R&W, group R, others R
  bool ok = (file != -1); //if file opened successfully

  size_t written = 0;
  while (ok && written < body.size()) {
    ssize_t n = write(file, body.data() + written, body.size() - written);
    if (n <= 0) {
      ok = false;
      break;
    }
    written += n;
  }
  if (file != -1) {
    close(file); //only closes if it was openeed to begin with
  }

  std::string status;
  if (!ok) {
    status = "HTTP/1.0 500 Internal Server Error";
  } else if (existed) {
    status = "HTTP/1.0 200 OK";
  } else {
    status = "HTTP/1.0 201 Created";
  }
  std::string empty = "";
  sendLine(sockFd, status);
  sendLine(sockFd, empty);
}

// **************************************************************************************
// * processConnection
// * -- process one connection/request.
// **************************************************************************************
// 1. Loop until the word “CLOSE” is sent over the network
    // a. Initialize std container (std::string, std::array etc) that will
    // hold the whole line.
    // b. Initialize a 10 byte buffer
    // c. Loop until the line terminator is found.
        // i. Read up to 10 bytes from the network with the read() system
        // call.
        // ii. Append the bytes received to the end of the container (may
        // be less than 10).
    // d. Send the whole contents of the container back to the client.
    // Don’t forget to convert it back to raw binary data.
    // e. Check for the word “CLOSE”
// 2. return

// Call readHeader()

  // If read header returned 400, send 400

  // If read header returned 404, call send404

  // 471: If read header returned 200, call sendFile
  
  // 598 students
  // - If the header was valid and the method was GET, call sendFile()
  // - If the header was valid and the method was HEAD, call a function to send back the header.
  // - If the header was valid and the method was POST, call a function to save the file to dis.

int processConnection(int sockFd) {
  long contentLength;
  std::string body;
  std::string method;
  std::string filename;
  int code = readHeader(sockFd, filename, method, body, contentLength);

  if (code == 400) {
    send400(sockFd);
  } else if (code == 404) {
    send404(sockFd);
  } else if (method == "GET"){
    sendFile(sockFd, filename);
  } else if (method == "HEAD") {
    sendHeader(sockFd, filename);
  } else if (method == "POST") {
    if (!readBody(sockFd, body, contentLength)) {
      send400(sockFd);
    } else {
      savePost(sockFd, filename, body);
    }
  }
  return 0;
}   

int main (int argc, char *argv[]) {


  // ********************************************************************
  // * Process the command line arguments
  // ********************************************************************
  int opt = 0;
  while ((opt = getopt(argc,argv,"d:")) != -1) {
    
    switch (opt) {
    case 'd':
      LOG_LEVEL = std::stoi(optarg);
      break;
    case ':':
    case '?':
    default:
      std::cout << "useage: " << argv[0] << " -d LOG_LEVEL" << std::endl;
      exit(EXIT_FAILURE);
    }
  }


  // *******************************************************************
  // * Catch all possible signals
  // ********************************************************************
  DEBUG << "Setting up signal handlers" << ENDL;
  signal(SIGINT, sig_handler); //catch SIGINT and send to signal handler
  

  
  // *******************************************************************
  // * Creating the inital socket using the socket() call.
  // ********************************************************************
  int listenFd = socket(AF_INET, SOCK_STREAM, 0); //IPv4 and TCP
  DEBUG << "Calling Socket() assigned file descriptor " << listenFd << ENDL;

  // do I need to check for socket failure?

  
  // ********************************************************************
  // * The bind() call takes a structure used to spefiy the details of the connection. 
  // *
  // * struct sockaddr_in servaddr;
  // *
  // On a cient it contains the address of the server to connect to. 
  // On the server it specifies which IP address and port to lisen for connections.
  // If you want to listen for connections on any IP address you use the
  // address INADDR_ANY
  // ********************************************************************
  // 3. // Bind socket address to a socket
  // 4. Loop until exitLoop == true.
  // a. Pick port number and fill out the struct sockaddr_in structure.
  // You need to fill in three fields for that structure:
  // i. .sin_family should contain the address family we are using.
  // We are using IPv4 so specify PF_INET;
  // ii. .s_addr should contain the address you want to listen on.
  // This is mostly applicable on systems with multiple
  // interfaces. Since we don’t care which one to use, we use
  // INADDR_ANY
  // iii. .sin_port should contain the port we want to listen on. Any
  // port number larger than 1028 is fine.
  // b. Call bind() system call.
  // c. Test to see if it succeeded
  // d. If success, set exitLoop to true.
  // e. If failure
  // i. If error indicates port is in use, pick another port.
  // ii. Otherwise, there is something wrong with your program, you
  // should exit and debug.
  int portNum = 1227; //choosing a starting port number
  struct sockaddr_in servaddr = {}; //initializes everything to 0
  servaddr.sin_family = PF_INET;
  servaddr.sin_addr.s_addr = INADDR_ANY;
  servaddr.sin_port = htons(portNum);
  
  bool exitLoop = false;
  while(!exitLoop) {
  // ********************************************************************
  // * Binding configures the socket with the parameters we have
  // * specified in the servaddr structure.  This step is implicit in
  // * the connect() call, but must be explicitly listed for servers.
  // *
  // * Don't forget to check to see if bind() fails because the port
  // * you picked is in use, and if the port is in use, pick a different one.
  // ********************************************************************
    //uint16_t port;
    DEBUG << "Calling bind()" << ENDL;
    int result = bind(listenFd, (struct sockaddr*)&servaddr, sizeof(servaddr));
    if (result == 0) {
      DEBUG << "Using port: " << portNum << ENDL;
      exitLoop = true;
    } else if (errno == EADDRINUSE) { //means port is already in use
      portNum++;
      servaddr.sin_port = htons(portNum);
      //can this loop endlessly??
    } else {
      FATAL << "bind failed: " << strerror(errno) << ENDL;
      close(listenFd);
      exit(EXIT_FAILURE);
    }
    
  }


  // ********************************************************************
  // * Setting the socket to the listening state is the second step
  // * needed to being accepting connections.  This creates a que for
  // * connections and starts the kernel listening for connections.
  // ********************************************************************
  //5. Configure the socket to accept connections with the listen() system call.
  DEBUG << "Calling listen()" << ENDL;
  int backlog = 10; //length of queue
  int listenResult = listen(listenFd, backlog);
  if (listenResult == -1) {
      FATAL << "listen() failed: " << strerror(errno) << ENDL;
      close(listenFd);
      exit(EXIT_FAILURE);
  }
  std::cout << "Using port: " << portNum << std::endl;

  // ********************************************************************
  // * The accept call will sleep, waiting for a connection.  When 
  // * a connection request comes in the accept() call creates a NEW
  // * socket with a new fd that will be used for the communication.
  // ********************************************************************
  int quitProgram = 0;
  while (!quitProgram) {
    int connFd = accept(listenFd, NULL, NULL); //int accept(int sockfd, struct sockaddr *addr, socklen_t *addrlen);
    DEBUG << "Calling connFd = accept(fd,NULL,NULL)." << ENDL;

    if (connFd == -1) {
      ERROR << "accept() failed: " << strerror(errno) << ENDL; //ERROR instead of FATAL bc we can continue and try again
      continue;
      //anything else?
    }

    DEBUG << "We have recieved a connection on " << connFd << ". Calling processConnection(" << connFd << ")" << ENDL;
    quitProgram = processConnection(connFd);
    
    DEBUG << "processConnection returned " << quitProgram << " (should always be 0)" << ENDL;
    DEBUG << "Closing file descriptor " << connFd << ENDL;
    close(connFd);
  }
  

  ERROR << "Program fell through to the end of main. A listening socket may have closed unexpectadly." << ENDL;
  closefrom(3);

}
