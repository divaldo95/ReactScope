import React, { useState, useEffect, useRef, useLayoutEffect } from 'react';
import { Button, Form, Badge, Accordion, ButtonGroup, InputGroup } from 'react-bootstrap';
import uPlot from 'uplot';
import 'bootstrap/dist/css/bootstrap.min.css';
import 'uplot/dist/uPlot.min.css';
import './App.css';

const CHANNELS = 8;
const SAMPLES = 128; 
const WS_URL = process.env.NODE_ENV === 'production'
  ? ((window.location.protocol === 'https:') ? 'wss://' : 'ws://') + window.location.host + "/ws"
  : "ws://localhost:8080/ws";
const COLORS = ["#e6194b", "#3cb44b", "#ffe119", "#4363d8", "#f58231", "#911eb4", "#46f0f0", "#f032e6"];
const H_DIVISIONS = 10;
const V_DIVISIONS = 8;

const calculateStats = (data) => {
    if (!data || data.length === 0) return { min: 0, max: 0, vpp: 0 };
    let min = 4096, max = 0;
    for (let i = 0; i < data.length; i++) {
        const val = data[i];
        if (val < min) min = val;
        if (val > max) max = val;
    }
    return { min, max, vpp: max - min };
};

function App() {
  const [isDark, setIsDark] = useState(true);
  const [connected, setConnected] = useState(false);
  const [socket, setSocket] = useState(null);
  const [isRunning, setIsRunning] = useState(true);
  const [showMath, setShowMath] = useState(true);

  // Vertical Scale State: 0=Fixed, 1=Auto, 2=Manual
  const [vScale, setVScale] = useState({ mode: 0, min: 0, max: 4096 });

  const [triggerVisible, setTriggerVisible] = useState(false);
  const triggerTimeoutRef = useRef(null);

  const [channels, setChannels] = useState(
      Array.from({ length: CHANNELS }, (_, i) => ({
          id: i, enabled: true, voltDiv: 1.0, offset: 0, 
          stats: { min: 0, max: 0, vpp: 0 }
      }))
  );

  const [trigger, setTrigger] = useState({
      mode: 'OR', sources: new Set([0]), level: 2048, slope: 'RISING'
  });

  const chartContainerRef = useRef(null);
  const uplotInst = useRef(null);
  const dataBuffer = useRef([
    Array.from({ length: SAMPLES }, (_, i) => i), 
    ...Array(CHANNELS).fill(Array(SAMPLES).fill(2048))
  ]);

  // --- WEBSOCKET ---
  useEffect(() => {
    const ws = new WebSocket(WS_URL);
    ws.binaryType = "arraybuffer";
    ws.onopen = () => setConnected(true);
    ws.onclose = () => setConnected(false);
    
    ws.onmessage = (event) => {
        if (event.data instanceof ArrayBuffer) {
            const view = new Uint16Array(event.data);
            for (let ch = 0; ch < CHANNELS; ch++) {
                dataBuffer.current[ch + 1] = Array.from(view.subarray(ch * SAMPLES, (ch + 1) * SAMPLES));
            }
        }
        else if (typeof event.data === "string") {
            const msg = JSON.parse(event.data);
            
            // INITIAL STATE SYNC
            if (msg.type === "INITIAL_STATE") {
               setIsRunning(msg.running);
               
               // Sync Vertical Scale
               if(msg.vScale) setVScale(msg.vScale);

               setTrigger({
                   level: msg.trigger.level,
                   slope: msg.trigger.slope,
                   mode: msg.trigger.mode,
                   sources: new Set(msg.trigger.sources)
               });
               
               const newChannels = Array.from({length: CHANNELS}, (_, i) => {
                   const cfg = msg.channels.find(c => c.id === i) || {};
                   return {
                       id: i,
                       enabled: cfg.enabled ?? true,
                       voltDiv: cfg.voltDiv ?? 1.0,
                       offset: cfg.offset ?? 0,
                       stats: { min: 0, max: 0, vpp: 0 }
                   };
               });
               setChannels(newChannels);
            }
            
            // INCREMENTAL UPDATE SYNC
            if (msg.type === "UPDATE") {
                if(msg.cmd === "START") setIsRunning(true);
                if(msg.cmd === "STOP") setIsRunning(false);
                if(msg.cmd === "SET_VOLT") setChannels(prev => prev.map(ch => ch.id===msg.ch ? {...ch, voltDiv:msg.val}:ch));
                if(msg.cmd === "TOGGLE_CH") setChannels(prev => prev.map(ch => ch.id===msg.ch ? {...ch, enabled:msg.enabled}:ch));
                if(msg.cmd === "SET_OFFSET") setChannels(prev => prev.map(ch => ch.id===msg.ch ? {...ch, offset:msg.val}:ch));
                if(msg.cmd === "SET_TRIGGER") setTrigger({mode:msg.mode, level:msg.level, slope:msg.slope, sources:new Set(msg.sources)});
                if(msg.cmd === "SET_V_SCALE") setVScale({mode:msg.mode, min:msg.min, max:msg.max});
            }
        }
    };
    setSocket(ws);
    return () => ws.close();
  }, []);

  // --- STATS LOOP ---
  useEffect(() => {
      if(!showMath) return;
      const interval = setInterval(() => {
          setChannels(prev => prev.map((ch, idx) => {
              if(!ch.enabled) return ch;
              return { ...ch, stats: calculateStats(dataBuffer.current[idx+1]) };
          }));
      }, 200); // a stat frissítése 200ms-onként van
      return () => clearInterval(interval);
  }, [showMath]);

  // --- CHART RENDERER ---
  useLayoutEffect(() => {
    if (!chartContainerRef.current) return;
    if (uplotInst.current) uplotInst.current.destroy();

    const rect = chartContainerRef.current.getBoundingClientRect();
    const gridColor = isDark ? "#333333" : "#dddddd";
    const axisColor = isDark ? "#888888" : "#666666";
    const bgColor = isDark ? "#000000" : "#ffffff";
    const zeroLineColor = isDark ? "#555555" : "#aaaaaa";

    const opts = {
      width: rect.width,
      height: rect.height,
      series: [
        { label: "Time" },
        ...channels.map((ch) => ({
          label: `CH${ch.id + 1}`, stroke: COLORS[ch.id], width: 2, show: ch.enabled, scale: `CH${ch.id}`
        }))
      ],
      axes: [
        {
          stroke: axisColor,
          grid: { show: true, stroke: gridColor, width: 1 },
          ticks: { show: true, stroke: axisColor, width: 1 },
          splits: (u, axisIdx, scaleMin, scaleMax) => {
             const range = scaleMax - scaleMin;
             const step = range / H_DIVISIONS;
             const splits = [];
             for(let i = 0; i <= H_DIVISIONS; i++) splits.push(scaleMin + (step * i));
             return splits;
          }
        },
        {
          scale: 'CH0', 
          stroke: axisColor,
          grid: {
            show: true,
            stroke: (u, val) => Math.abs(val) < 10 ? zeroLineColor : gridColor,
            width: 1,
          },
          splits: (u, axisIdx, scaleMin, scaleMax) => {
             const step = (scaleMax - scaleMin) / V_DIVISIONS;
             const splits = [];
             for(let i = 0; i <= V_DIVISIONS; i++) splits.push(scaleMin + (step * i));
             return splits;
          }
        }
      ],
      scales: {
        x: { time: false },
        ...channels.reduce((acc, ch) => {
            // SCALE LOGIC
            let range;
            let auto = false;

            if (vScale.mode === 0) { // FIXED
                const center = 2048 - ch.offset;
                range = [center - 2048, center + 2048];
            } 
            else if (vScale.mode === 1) { // AUTO
                auto = true;
                range = undefined;
            } 
            else if (vScale.mode === 2) { // MANUAL
                range = [vScale.min, vScale.max];
            }

            acc[`CH${ch.id}`] = { auto, range };
            return acc;
        }, {})
      },
      chart: { background: bgColor }
    };

    uplotInst.current = new uPlot(opts, dataBuffer.current, chartContainerRef.current);

    const resizeObserver = new ResizeObserver(entries => {
      if (!uplotInst.current) return;
      for (let entry of entries) {
        uplotInst.current.setSize({ width: entry.contentRect.width, height: entry.contentRect.height });
      }
    });
    resizeObserver.observe(chartContainerRef.current);

    let animId;
    const loop = () => {
      if (uplotInst.current) uplotInst.current.setData(dataBuffer.current);
      animId = requestAnimationFrame(loop);
    };
    loop();

    return () => {
      resizeObserver.disconnect();
      cancelAnimationFrame(animId);
      uplotInst.current && uplotInst.current.destroy();
    };
  }, [isDark, channels, vScale]); // Re-render when vScale changes

  // --- HELPERS ---
  const sendCmd = (obj) => socket?.readyState === 1 && socket.send(JSON.stringify(obj));

  const updateVScale = (updates) => {
      const newState = { ...vScale, ...updates };
      setVScale(newState);
      sendCmd({ cmd: "SET_V_SCALE", mode: newState.mode, min: newState.min, max: newState.max });
  };

  const updateChannel = (id, newProps) => {
      setChannels(prev => prev.map(ch => {
          if (ch.id !== id) return ch;
          const updated = { ...ch, ...newProps };
          if(newProps.enabled !== undefined) sendCmd({ cmd: "TOGGLE_CH", ch: id, enabled: updated.enabled });
          if(newProps.voltDiv !== undefined) sendCmd({ cmd: "SET_VOLT", ch: id, val: parseFloat(updated.voltDiv) });
          if(newProps.offset !== undefined) sendCmd({ cmd: "SET_OFFSET", ch: id, val: updated.offset });
          return updated;
      }));
  };

  const updateTrigger = (key, val) => {
      const newTrigger = { ...trigger, [key]: val };
      setTrigger(newTrigger);
      if (key === 'level') {
          setTriggerVisible(true);
          if (triggerTimeoutRef.current) clearTimeout(triggerTimeoutRef.current);
          triggerTimeoutRef.current = setTimeout(() => setTriggerVisible(false), 2000);
      }
      sendCmd({ cmd: "SET_TRIGGER", mode: newTrigger.mode, sources: Array.from(newTrigger.sources), level: newTrigger.level, slope: newTrigger.slope });
  };

  return (
    <div className="app-grid" data-bs-theme={isDark ? "dark" : "light"}>
        {/* HEADER */}
        <div className="header-area">
            <h4 className="m-0">ReactScope</h4>
            <div className="d-flex gap-3 align-items-center">
                <Form.Check type="switch" label={isDark?"Dark":"Light"} checked={isDark} onChange={()=>setIsDark(!isDark)}/>
                <Button size="sm" variant={showMath ? "primary" : "outline-secondary"} onClick={()=>setShowMath(!showMath)}>🔢 Measurements</Button>
                <Badge bg={connected?"success":"danger"}>{connected?"CONNECTED":"DISCONNECTED"}</Badge>
            </div>
        </div>

        {/* CONTENT */}
        <div className="content-area">
            {/* LEFT: SCOPE */}
            <div className="scope-panel">
                <div ref={chartContainerRef} style={{position:'absolute', top:0, left:0, width:'100%', height:'100%'}}/>
                <div className="trigger-line" style={{
                    position: 'absolute', left: 0, right: 0,
                    bottom: `${(trigger.level / 4096) * 100}%`, 
                    borderTop: '1px dashed #ffeb3b', height: 0,
                    opacity: triggerVisible ? 0.8 : 0.0, pointerEvents: 'none', zIndex: 10
                }}>
                    {triggerVisible && <span style={{position:'absolute', right:5, bottom:2, color:'#ffeb3b', fontSize:'0.7rem', background:'#00000080', padding:'0 4px'}}>{trigger.level}</span>}
                </div>
            </div>

            {/* RIGHT: CONTROLS */}
            <div className="controls-panel">
                <div className="controls-scroll">
                    <Accordion defaultActiveKey={['0', '1', '2']} alwaysOpen flush>
                        {/* GLOBAL */}
                        <Accordion.Item eventKey="0">
                            <Accordion.Header>Global Controls</Accordion.Header>
                            <Accordion.Body>
                                <div className="d-grid gap-2 mb-3">
                                    <Button variant={isRunning?"danger":"success"} onClick={()=>{setIsRunning(!isRunning); sendCmd({cmd:!isRunning?"START":"STOP"})}}>
                                        {isRunning ? "⏹ STOP" : "▶ RUN"}
                                    </Button>
                                </div>
                                {
                                    /*
                                    Ide lehet betenni nyugodtan plusz gombokat, pl:
                                    <div className="d-grid gap-2 mb-3">
                                        <Button variant={isRunning?"danger":"success"} onClick={()=>{sendCmd({cmd:"TEST_CMD"})}}>
                                            TEST BTN
                                        </Button>
                                    </div>
                                    */
                                }
                                <Form.Label>Vertical Scale</Form.Label>
                                <ButtonGroup className="w-100 mb-2">
                                    <Button size="sm" variant={vScale.mode===0 ? "secondary" : "outline-secondary"} onClick={()=>updateVScale({mode:0})}>Fixed</Button>
                                    <Button size="sm" variant={vScale.mode===1 ? "secondary" : "outline-secondary"} onClick={()=>updateVScale({mode:1})}>Auto</Button>
                                    <Button size="sm" variant={vScale.mode===2 ? "secondary" : "outline-secondary"} onClick={()=>updateVScale({mode:2})}>Manual</Button>
                                </ButtonGroup>
                                
                                {vScale.mode === 2 && (
                                    <InputGroup size="sm" className="mb-3">
                                        <InputGroup.Text>Min</InputGroup.Text>
                                        <Form.Control type="number" value={vScale.min} onChange={(e)=>updateVScale({min: parseInt(e.target.value)})}/>
                                        <InputGroup.Text>Max</InputGroup.Text>
                                        <Form.Control type="number" value={vScale.max} onChange={(e)=>updateVScale({max: parseInt(e.target.value)})}/>
                                    </InputGroup>
                                )}

                                <Form.Label>Timebase</Form.Label>
                                <Form.Range min={0} max={5} defaultValue={2} onChange={(e)=>sendCmd({cmd:"SET_TIME", index: parseInt(e.target.value)})}/>
                            </Accordion.Body>
                        </Accordion.Item>

                        {/* TRIGGER */}
                        <Accordion.Item eventKey="1">
                            <Accordion.Header>Trigger</Accordion.Header>
                            <Accordion.Body>
                                <Form.Label>Level ({trigger.level})</Form.Label>
                                <Form.Range min={0} max={4096} value={trigger.level} onChange={(e)=>updateTrigger('level', parseInt(e.target.value))} />
                                <div className="d-flex justify-content-between gap-2 mb-2">
                                    <ButtonGroup size="sm" className="w-50">
                                        <Button variant={trigger.slope==='RISING'?'primary':'outline-secondary'} onClick={()=>updateTrigger('slope','RISING')}>⎍ Rise</Button>
                                        <Button variant={trigger.slope==='FALLING'?'primary':'outline-secondary'} onClick={()=>updateTrigger('slope','FALLING')}>⎂ Fall</Button>
                                    </ButtonGroup>
                                    <ButtonGroup size="sm" className="w-50">
                                        <Button variant={trigger.mode==='OR'?'info':'outline-secondary'} onClick={()=>updateTrigger('mode','OR')}>OR</Button>
                                        <Button variant={trigger.mode==='AND'?'info':'outline-secondary'} onClick={()=>updateTrigger('mode','AND')}>AND</Button>
                                    </ButtonGroup>
                                </div>
                                <div className="d-flex flex-wrap gap-1">
                                    {channels.map(ch => (
                                        <Button key={ch.id} size="sm" variant={trigger.sources.has(ch.id)?"warning":"outline-secondary"} 
                                            onClick={()=>{
                                                const newS = new Set(trigger.sources);
                                                newS.has(ch.id)?newS.delete(ch.id):newS.add(ch.id);
                                                setTrigger({...trigger, sources: newS});
                                                sendCmd({cmd:"SET_TRIGGER", mode:trigger.mode, sources:Array.from(newS), level:trigger.level, slope:trigger.slope});
                                            }} style={{width:'30px', padding:'0'}}>{ch.id+1}</Button>
                                    ))}
                                </div>
                            </Accordion.Body>
                        </Accordion.Item>

                        {/* CHANNELS */}
                        <Accordion.Item eventKey="2">
                            <Accordion.Header>Channels</Accordion.Header>
                            <Accordion.Body className="p-0">
                                {channels.map((ch) => (
                                    <div key={ch.id} className="p-2 border-bottom">
                                        <div className="d-flex justify-content-between align-items-center">
                                            <Form.Check type="switch" checked={ch.enabled} onChange={(e)=>updateChannel(ch.id, {enabled: e.target.checked})}
                                                label={<span style={{color: COLORS[ch.id], fontWeight:'bold'}}>CH {ch.id+1}</span>}/>
                                            <Form.Select size="sm" style={{width:'70px'}} value={ch.voltDiv} onChange={(e)=>updateChannel(ch.id, {voltDiv: e.target.value})} disabled={!ch.enabled}>
                                                <option value="1">x1</option><option value="10">x10</option>
                                            </Form.Select>
                                        </div>
                                        {ch.enabled && (
                                            <>
                                                <div className="d-flex align-items-center gap-2 mt-1">
                                                    <small className="text-secondary" style={{width:'30px'}}>Ofs</small>
                                                    <Form.Range size="sm" min={-2048} max={2048} step={64} value={ch.offset} onChange={(e)=>updateChannel(ch.id, {offset: parseInt(e.target.value)})}/>
                                                    <Button size="sm" variant="outline-secondary" style={{padding:'0 5px'}} title="Reset Offset" onClick={()=>updateChannel(ch.id, {offset: 0})}>⟲</Button>
                                                </div>
                                                {showMath && <div className="d-flex justify-content-between small text-secondary mt-1 px-2 rounded bg-body-tertiary" style={{fontSize:'0.75rem'}}><span>Min:{Math.round(ch.stats.min)}</span><span>Max:{Math.round(ch.stats.max)}</span><span className="fw-bold">Vpp:{Math.round(ch.stats.vpp)}</span></div>}
                                            </>
                                        )}
                                    </div>
                                ))}
                            </Accordion.Body>
                        </Accordion.Item>
                    </Accordion>
                </div>
            </div>
        </div>
    </div>
  );
}

export default App;