// Package wasmplug stands in for nina-live's package of that name in the radio's module tests: the same calls,
// answered by the C++ module host (WIRE_DRIVER) in a process of its own. The tests are not changed.
package wasmplug

import (
	"bufio"
	"context"
	"errors"
	"fmt"
	"io"
	"os"
	"os/exec"
	"strings"
	"sync"
	"time"
)

// Audio is the plugin host's audio client.
type Audio interface {
	Do(ctx context.Context, op, arg string) (string, error)
}

// Config is what the radio's tests set of nina-live's.
type Config struct {
	Name, Data  string
	Tick        time.Duration
	Log         io.Writer
	Services    map[string]string
	Now         func() time.Time
	Tell        func(action string, arg []byte) error
	Audio       Audio
	Interpret   bool
	MemoryPages uint32
}

// Plugin is a module loaded in the driver.
type Plugin struct {
	mu   sync.Mutex
	cfg  Config
	cmd  *exec.Cmd
	in   io.WriteCloser
	out  *bufio.Reader
	back *os.File
}

// Load starts a driver and loads the module in it.
func Load(_ context.Context, wasm []byte, cfg Config) (*Plugin, error) {
	f := cfg.Data + "/module.wasm"
	if err := os.WriteFile(f, wasm, 0o600); err != nil {
		return nil, err
	}
	pages, audio := cfg.MemoryPages, "none"
	if pages == 0 {
		pages = 1024
	}
	if cfg.Audio != nil {
		audio = "audio"
	}
	args := []string{f, fmt.Sprint(pages), "5000", audio}
	for k, v := range cfg.Services {
		args = append(args, k+"="+strings.TrimPrefix(v, "unix://"))
	}
	p := &Plugin{cfg: cfg, cmd: exec.Command(os.Getenv("WIRE_DRIVER"), args...)}
	r, w, err := os.Pipe()
	if err != nil {
		return nil, err
	}
	p.back, p.cmd.ExtraFiles, p.cmd.Stderr = w, []*os.File{r}, os.Stderr
	p.in, _ = p.cmd.StdinPipe()
	o, _ := p.cmd.StdoutPipe()
	p.out = bufio.NewReader(o)
	if err := p.cmd.Start(); err != nil {
		return nil, err
	}
	r.Close()
	_, _, err = p.ask("load", "", "", "")
	return p, err
}

func (p *Plugin) ask(op, a, b, c string) (int, []byte, error) {
	p.mu.Lock()
	defer p.mu.Unlock()
	fmt.Fprintf(p.in, "%s %d %d %d %d\n%s%s%s", op, p.cfg.Now().UnixMilli(), len(a), len(b), len(c), a, b, c)
	for {
		var word string
		var number, n int
		line, err := p.out.ReadString('\n')
		if err != nil {
			return 0, nil, fmt.Errorf("the host ended: %w", err)
		}
		fmt.Sscan(line, &word, &number, &n)
		text := make([]byte, n)
		if _, err := io.ReadFull(p.out, text); err != nil {
			return 0, nil, err
		}
		switch word {
		case "log":
			fmt.Fprintf(p.cfg.Log, "%s\n", text)
		case "tell":
			p.cfg.Tell(string(text[:number]), text[number:])
		case "audio":
			s, err := p.cfg.Audio.Do(context.Background(), string(text[:number]), string(text[number:]))
			if err != nil {
				s = err.Error()
			}
			fmt.Fprintf(p.back, "%d %s", len(s), s)
		case "done":
			return number, text, nil
		default:
			return number, nil, errors.New(string(text))
		}
	}
}

// Tool calls one of its tools.
func (p *Plugin) Tool(_ context.Context, name, args []byte) ([]byte, error) {
	_, b, err := p.ask("tool", string(name), string(args), "")
	return b, err
}

// UI asks one of its routes.
func (p *Plugin) UI(_ context.Context, method, path, body []byte) (int, []byte, error) {
	return p.ask("ui", string(method), string(path), string(body))
}

// Tick is a second of its host's loop.
func (p *Plugin) Tick(context.Context) error { _, _, err := p.ask("k", "", "", ""); return err }

// AudioEvent gives it a decision of the audio service.
func (p *Plugin) AudioEvent(_ context.Context, e []byte) error {
	_, _, err := p.ask("event", string(e), "", "")
	return err
}

// Pages is its memory's size.
func (p *Plugin) Pages() uint32 { n, _, _ := p.ask("pages", "", "", ""); return uint32(n) }

// Close ends its driver.
func (p *Plugin) Close(context.Context) error { p.in.Close(); return p.cmd.Wait() }
