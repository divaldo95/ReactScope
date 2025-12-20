# ReactScope
## C++ software
### Description
Currently this software is generating 8 Channel x 128 Samples and sends them to a ReactJS frontend over websockets. It serves the frontend (placed in `www` folder), so clients can connect over the specified port.

### Prerequisities
* Linux (Tested on Ubuntu):
```
sudo apt update
sudo apt install libwebsocketpp-dev libboost-all-dev nlohmann-json3-dev cmake build-essential
```

### Building
```
cd cpp
mkdir build && cd build
cmake ../
make -jN (where N is the number of jobs to run simultaneously)
```

### Running
Simply call `./osc_server`. Port can be changed by using `-p PORT`.

## ReactJS frontend
### Description
It connects to the server and displays the sent waveforms. It can control a few things as an example:
- Start/Stop measurement
- Time/Div
- Trigger modes and level
- Enable/Disable channels
The frontend has the ability to calculate minimum value, maximum value and Vpp per channel. It can offset each channel.
Offers dark and light theme.

### Prerequisities for building
* [NodeJS](https://nodejs.org/en/download)
```
curl -o- https://raw.githubusercontent.com/nvm-sh/nvm/v0.40.3/install.sh | bash
```

### Prepareing the first run
```
cd react-scope
npm install # First time only
```

### Running in development mode
When changes must be made it is the easiest way to run in development mode. In that case the application will automatically reload when the code changes on the fly.
It will open a new port where the development page is served. Make sure that the websockets port is matching with the running server's port.
```
cd react-scope
npm run dev
``` 

### Making a final version
As the C++ code can serve the frontend application it is the best to build the latest version and copy it to the server's www folder. In that case the application can be run with a single command and the users can connect to it directly.
```
npm run build
cp -R ./dist/* ../cpp/build/www/
```