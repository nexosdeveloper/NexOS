const http = require('http');
const fs = require('fs');
const path = require('path');

const PORT = 3000;
const ISO_PATH = path.join(__dirname, 'public', 'nexos.iso');
const SRC_PATH = path.join(__dirname, 'public', 'nexos-src.tar.gz');

const MIME = {
  '.html': 'text/html; charset=utf-8',
  '.css': 'text/css; charset=utf-8',
  '.png': 'image/png',
  '.ico': 'image/x-icon',
};

function serveFile(res, filePath, contentType) {
  fs.readFile(filePath, (err, data) => {
    if (err) {
      res.writeHead(404, { 'Content-Type': 'text/plain; charset=utf-8' });
      res.end('404 Not Found');
      return;
    }
    res.writeHead(200, { 'Content-Type': contentType });
    res.end(data);
  });
}

function formatBytes(bytes) {
  if (bytes < 1024) return bytes + ' B';
  if (bytes < 1024 * 1024) return (bytes / 1024).toFixed(1) + ' KB';
  return (bytes / (1024 * 1024)).toFixed(2) + ' MB';
}

const server = http.createServer((req, res) => {
  const url = req.url.split('?')[0];

  if (url === '/src' || url === '/nexos-src.tar.gz') {
    fs.stat(SRC_PATH, (err, stats) => {
      if (err || !stats.isFile()) {
        res.writeHead(404, { 'Content-Type': 'text/plain; charset=utf-8' });
        res.end('Source not found. Run "make src" first.');
        return;
      }
      res.writeHead(200, {
        'Content-Type': 'application/gzip',
        'Content-Disposition': 'attachment; filename="nexos-src.tar.gz"',
        'Content-Length': stats.size,
      });
      fs.createReadStream(SRC_PATH).pipe(res);
    });
    return;
  }

  if (url === '/iso' || url === '/nexos.iso') {
    fs.stat(ISO_PATH, (err, stats) => {
      if (err || !stats.isFile()) {
        res.writeHead(404, { 'Content-Type': 'text/plain; charset=utf-8' });
        res.end('ISO not found. Run "make iso" in NexOS directory first.');
        return;
      }
      const size = stats.size;
      res.writeHead(200, {
        'Content-Type': 'application/octet-stream',
        'Content-Disposition': 'attachment; filename="nexos.iso"',
        'Content-Length': size,
      });
      const stream = fs.createReadStream(ISO_PATH);
      stream.pipe(res);
      stream.on('error', () => {
        res.writeHead(500);
        res.end('Stream error');
      });
    });
    return;
  }

  const filePath = url === '/' ? path.join(__dirname, 'public', 'index.html')
    : path.join(__dirname, 'public', url);

  const ext = path.extname(filePath);
  const contentType = MIME[ext] || 'application/octet-stream';

  serveFile(res, filePath, contentType);
});

fs.stat(ISO_PATH, (err, stats) => {
  if (err || !stats.isFile()) {
    console.log('WARNING: nexos.iso not found. Run "make iso" first.');
  } else {
    console.log(`nexos.iso found: ${formatBytes(stats.size)}`);
  }
});

server.listen(PORT, '0.0.0.0', () => {
  console.log(`NexOS website: http://localhost:${PORT}`);
  console.log(`Download ISO: http://localhost:${PORT}/iso`);
  console.log(`Download src: http://localhost:${PORT}/src`);
});
