// src/hooks/useOscilloscope.js
import { useEffect, useRef, useState, useCallback } from 'react';

export const useOscilloscope = (url) => {
  const socketRef = useRef(null);
  const [isConnected, setIsConnected] = useState(false);
  
  // We use a ref for data to avoid triggering re-renders on every single packet
  // The Chart component will read from this ref on its own animation loop
  const dataRef = useRef([[], [], [], [], [], [], [], [], []]); // 0: Time, 1-8: Channels

  // Send commands back to C++
  const sendCommand = useCallback((command) => {
    if (socketRef.current?.readyState === WebSocket.OPEN) {
      socketRef.current.send(JSON.stringify(command));
    }
  }, []);

  useEffect(() => {
    socketRef.current = new WebSocket(url);

    socketRef.current.onopen = () => setIsConnected(true);
    socketRef.current.onclose = () => setIsConnected(false);

    socketRef.current.onmessage = (event) => {
      // Assuming C++ sends binary/blob or JSON array of current chunk
      // Parsing logic here to push to dataRef.current
      // For high performance, use Binary Arrays (ArrayBuffer) from C++
      const packet = JSON.parse(event.data);
      
      // Efficiently append data and slice old data (Circular buffer logic)
      // This is a simplified example
      const maxPoints = 1000;
      const newTime = dataRef.current[0].concat(packet.timestamp);
      
      // Update Time Axis
      dataRef.current[0] = newTime.slice(-maxPoints);

      // Update 8 Channels
      for (let i = 1; i <= 8; i++) {
        const newData = dataRef.current[i].concat(packet[`ch${i}`]);
        dataRef.current[i] = newData.slice(-maxPoints);
      }
    };

    return () => socketRef.current.close();
  }, [url]);

  return { isConnected, dataRef, sendCommand };
};