import { Injectable, OnDestroy, computed, inject, signal } from '@angular/core';
import { Subscription } from 'rxjs';
import { classifySequence } from '../protocol/sequence';
import { TelemetryPacket } from '../protocol/telemetry-decoder';
import { GroundStatsReply } from '../protocol/ws-protocol';
import { GroundWsService } from './ground-ws.service';

export interface DroneState {
  droneId: number;
  lastSequence: number;
  x: number;
  y: number;
  altitude: number;
  heading: number;
  battery: number;
  flags: number;
  lastUpdatedPerfMs: number;
  lastUpdatedWallMs: number;
  stale: boolean;
}

export const STALE_THRESHOLD_MS = 1000;

@Injectable({ providedIn: 'root' })
export class FleetStoreService implements OnDestroy {
  private readonly ws = inject(GroundWsService);

  // Hot-path mutable map read directly by 60fps Canvas rAF loop.
  readonly dronesMap = new Map<number, DroneState>();

  // Throttled 10 Hz signals for DOM components.
  readonly fleetList = signal<DroneState[]>([]);
  readonly selectedDroneId = signal<number | null>(null);
  readonly groundStats = signal<GroundStatsReply>({
    type: 'stats',
    accepted: 0,
    rejected: 0,
    lost: 0,
    late: 0,
  });

  readonly selectedDrone = computed<DroneState | null>(() => {
    const id = this.selectedDroneId();
    if (id === null) return null;
    return this.fleetList().find((d) => d.droneId === id) ?? null;
  });

  readonly activeCount = computed(() => this.fleetList().filter((d) => !d.stale).length);
  readonly staleCount = computed(() => this.fleetList().filter((d) => d.stale).length);

  private unsubTelemetry: (() => void) | null = null;
  private textSub: Subscription | null = null;
  private snapshotTimer: ReturnType<typeof setInterval> | null = null;
  private statsTimer: ReturnType<typeof setInterval> | null = null;

  constructor() {
    this.unsubTelemetry = this.ws.onTelemetry((pkt) => this.ingestPacket(pkt));
    this.textSub = this.ws.textMessages$.subscribe((msg) => {
      if (
        msg &&
        typeof msg === 'object' &&
        (msg as { type?: string }).type === 'stats'
      ) {
        this.groundStats.set(msg as GroundStatsReply);
      }
    });

    if (typeof window !== 'undefined') {
      this.snapshotTimer = setInterval(() => this.publishSnapshot(), 100);
      this.statsTimer = setInterval(() => {
        if (this.ws.connectionState() === 'connected') {
          this.ws.sendJson({ type: 'stats' });
        }
      }, 2000);
    }
  }

  selectDrone(droneId: number | null): void {
    this.selectedDroneId.set(droneId);
  }

  ingestPacket(pkt: TelemetryPacket): void {
    const existing = this.dronesMap.get(pkt.droneId);
    const seqRes = classifySequence(existing?.lastSequence, pkt.sequence);
    if (seqRes.status === 'late_or_duplicate') {
      return;
    }

    const nowPerf = performance.now();
    const nowWall = Date.now();
    if (existing) {
      existing.lastSequence = pkt.sequence;
      existing.x = pkt.x;
      existing.y = pkt.y;
      existing.altitude = pkt.altitude;
      existing.heading = pkt.heading;
      existing.battery = pkt.battery;
      existing.flags = pkt.flags;
      existing.lastUpdatedPerfMs = nowPerf;
      existing.lastUpdatedWallMs = nowWall;
      existing.stale = false;
    } else {
      this.dronesMap.set(pkt.droneId, {
        droneId: pkt.droneId,
        lastSequence: pkt.sequence,
        x: pkt.x,
        y: pkt.y,
        altitude: pkt.altitude,
        heading: pkt.heading,
        battery: pkt.battery,
        flags: pkt.flags,
        lastUpdatedPerfMs: nowPerf,
        lastUpdatedWallMs: nowWall,
        stale: false,
      });
    }
  }

  private publishSnapshot(): void {
    const now = performance.now();
    const list: DroneState[] = [];
    for (const d of this.dronesMap.values()) {
      d.stale = now - d.lastUpdatedPerfMs > STALE_THRESHOLD_MS;
      list.push({ ...d });
    }
    list.sort((a, b) => a.droneId - b.droneId);
    this.fleetList.set(list);
  }

  ngOnDestroy(): void {
    this.unsubTelemetry?.();
    this.textSub?.unsubscribe();
    if (this.snapshotTimer !== null) clearInterval(this.snapshotTimer);
    if (this.statsTimer !== null) clearInterval(this.statsTimer);
  }
}
