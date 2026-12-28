import { Injectable, OnDestroy, inject, signal } from '@angular/core';
import { Subscription } from 'rxjs';
import {
  CommandReply,
  CommandReplyStatus,
  CommandRequest,
  DroneCommandName,
} from '../protocol/ws-protocol';
import { GroundWsService } from './ground-ws.service';

export interface CommandStatusEntry {
  requestId: number;
  droneId: number;
  command: DroneCommandName;
  status: 'pending' | CommandReplyStatus;
  timestampMs: number;
}

@Injectable({ providedIn: 'root' })
export class CommandService implements OnDestroy {
  private readonly ws = inject(GroundWsService);

  readonly lastCommand = signal<CommandStatusEntry | null>(null);

  private nextRequestId = 1;
  private pending = new Map<
    number,
    { entry: CommandStatusEntry; timer: ReturnType<typeof setTimeout> }
  >();
  private textSub: Subscription | null = null;

  constructor() {
    this.textSub = this.ws.textMessages$.subscribe((msg) => {
      if (!msg || typeof msg !== 'object') return;
      const obj = msg as Partial<CommandReply>;
      if (typeof obj.requestId === 'number' && typeof obj.status === 'string') {
        this.resolve(obj.requestId, obj.status);
      }
    });
  }

  sendCommand(droneId: number, command: DroneCommandName): void {
    const requestId = this.nextRequestId++;
    const entry: CommandStatusEntry = {
      requestId,
      droneId,
      command,
      status: 'pending',
      timestampMs: Date.now(),
    };
    this.lastCommand.set(entry);

    const req: CommandRequest = { requestId, droneId, command };
    if (!this.ws.sendJson(req)) {
      this.lastCommand.set({ ...entry, status: 'rejected' });
      return;
    }

    const timer = setTimeout(() => {
      this.resolve(requestId, 'timeout');
    }, 2500);

    this.pending.set(requestId, { entry, timer });
  }

  private resolve(requestId: number, status: CommandReplyStatus): void {
    const item = this.pending.get(requestId);
    if (!item) return;
    clearTimeout(item.timer);
    this.pending.delete(requestId);

    const updated: CommandStatusEntry = {
      ...item.entry,
      status,
      timestampMs: Date.now(),
    };
    this.lastCommand.set(updated);
  }

  ngOnDestroy(): void {
    this.textSub?.unsubscribe();
    for (const item of this.pending.values()) {
      clearTimeout(item.timer);
    }
    this.pending.clear();
  }
}
