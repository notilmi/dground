import { Injectable, OnDestroy, signal } from '@angular/core';
import { Subject } from 'rxjs';
import { decodeTelemetry, TelemetryPacket } from '../protocol/telemetry-decoder';

export type WsConnectionState = 'connecting' | 'connected' | 'disconnected';

@Injectable({ providedIn: 'root' })
export class GroundWsService implements OnDestroy {
  readonly connectionState = signal<WsConnectionState>('disconnected');
  readonly textMessages$ = new Subject<unknown>();

  private ws: WebSocket | null = null;
  private reconnectTimer: ReturnType<typeof setTimeout> | null = null;
  private reconnectDelayMs = 500;
  private destroyed = false;
  private url = 'ws://localhost:9002';
  private telemetryListeners = new Set<(pkt: TelemetryPacket) => void>();

  connect(url = 'ws://localhost:9002'): void {
    this.url = url;
    this.destroyed = false;
    this.openSocket();
  }

  onTelemetry(listener: (pkt: TelemetryPacket) => void): () => void {
    this.telemetryListeners.add(listener);
    return () => this.telemetryListeners.delete(listener);
  }

  sendJson(payload: unknown): boolean {
    if (!this.ws || this.ws.readyState !== WebSocket.OPEN) {
      return false;
    }
    this.ws.send(JSON.stringify(payload));
    return true;
  }

  ngOnDestroy(): void {
    this.destroyed = true;
    if (this.reconnectTimer !== null) {
      clearTimeout(this.reconnectTimer);
      this.reconnectTimer = null;
    }
    if (this.ws) {
      this.ws.close();
      this.ws = null;
    }
    this.textMessages$.complete();
  }

  private openSocket(): void {
    if (this.destroyed || typeof WebSocket === 'undefined') return;
    if (this.ws && (this.ws.readyState === WebSocket.OPEN || this.ws.readyState === WebSocket.CONNECTING)) {
      return;
    }

    this.connectionState.set('connecting');
    const socket = new WebSocket(this.url);
    socket.binaryType = 'arraybuffer';
    this.ws = socket;

    socket.onopen = () => {
      if (this.destroyed) return;
      this.reconnectDelayMs = 500;
      this.connectionState.set('connected');
    };

    socket.onmessage = (event: MessageEvent) => {
      if (event.data instanceof ArrayBuffer) {
        const res = decodeTelemetry(event.data);
        if (res.ok) {
          for (const listener of this.telemetryListeners) {
            listener(res.value);
          }
        }
      } else if (typeof event.data === 'string') {
        try {
          this.textMessages$.next(JSON.parse(event.data));
        } catch {
          // Ignore malformed JSON frames
        }
      }
    };

    socket.onclose = () => {
      if (this.ws === socket) {
        this.ws = null;
      }
      if (this.destroyed) return;
      this.connectionState.set('disconnected');
      this.scheduleReconnect();
    };

    socket.onerror = () => {
      socket.close();
    };
  }

  private scheduleReconnect(): void {
    if (this.destroyed || this.reconnectTimer !== null) return;
    const delay = this.reconnectDelayMs;
    this.reconnectDelayMs = Math.min(5000, this.reconnectDelayMs * 2);
    this.reconnectTimer = setTimeout(() => {
      this.reconnectTimer = null;
      this.openSocket();
    }, delay);
  }
}
