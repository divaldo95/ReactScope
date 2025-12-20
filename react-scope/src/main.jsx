import { StrictMode } from 'react'
import { createRoot } from 'react-dom/client'
import { Container } from 'react-bootstrap';
import 'bootstrap/dist/css/bootstrap.min.css';
import './index.css'
import App from './App.jsx'

createRoot(document.getElementById('root')).render(
  <StrictMode>
    <Container fluid tag="main">
      <App />
    </Container>
  </StrictMode>,
)
