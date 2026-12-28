import {
  AfterViewInit,
  ChangeDetectionStrategy,
  Component,
  ElementRef,
  OnDestroy,
  ViewChild,
  inject,
} from '@angular/core';
import { HlmButtonImports } from '@spartan-ng/helm/button';
import { TelemetryFlag } from '../../core/protocol/telemetry-decoder';
import {
  DroneState,
  FleetStoreService,
  STALE_THRESHOLD_MS,
} from '../../core/services/fleet-store.service';

const HOME_X = 5000;
const HOME_Y = 5000;

@Component({
  selector: 'app-radar-canvas',
  standalone: true,
  imports: [HlmButtonImports],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <div class="relative h-full w-full overflow-hidden bg-slate-950">
      <canvas
        #canvas
        class="block h-full w-full cursor-crosshair"
        (click)="onClick($event)"
        (wheel)="onWheel($event)"
        (pointerdown)="onPointerDown($event)"
        (pointermove)="onPointerMove($event)"
        (pointerup)="onPointerUp($event)"
        (pointerleave)="onPointerUp($event)"
      ></canvas>

      <div class="absolute bottom-3 left-3 flex items-center gap-2">
        <button hlmBtn variant="secondary" size="sm" (click)="resetView()">
          Reset View
        </button>
        <span class="rounded bg-card/80 px-2 py-1 text-[11px] font-mono text-muted-foreground">
          Home (500m, 500m) · Scroll to zoom · Drag to pan
        </span>
      </div>
    </div>
  `,
})
export class RadarCanvasComponent implements AfterViewInit, OnDestroy {
  @ViewChild('canvas', { static: true })
  private readonly canvasRef!: ElementRef<HTMLCanvasElement>;

  private readonly store = inject(FleetStoreService);

  private rafId: number | null = null;
  private resizeObserver: ResizeObserver | null = null;

  // World units (0.1 m) -> pixels
  private scale = 0.14;
  private panX = 0;
  private panY = 0;
  private dragging = false;
  private dragMoved = false;
  private lastPointerX = 0;
  private lastPointerY = 0;

  ngAfterViewInit(): void {
    const canvas = this.canvasRef.nativeElement;
    this.syncSize(canvas);
    if (typeof ResizeObserver !== 'undefined') {
      this.resizeObserver = new ResizeObserver(() => this.syncSize(canvas));
      this.resizeObserver.observe(canvas);
    }

    const loop = () => {
      this.draw();
      this.rafId = requestAnimationFrame(loop);
    };
    if (typeof requestAnimationFrame !== 'undefined') {
      this.rafId = requestAnimationFrame(loop);
    }
  }

  ngOnDestroy(): void {
    if (this.rafId !== null) cancelAnimationFrame(this.rafId);
    this.resizeObserver?.disconnect();
  }

  resetView(): void {
    this.scale = 0.14;
    this.panX = 0;
    this.panY = 0;
  }

  onWheel(event: WheelEvent): void {
    event.preventDefault();
    const factor = event.deltaY < 0 ? 1.12 : 0.89;
    this.scale = Math.min(2.0, Math.max(0.02, this.scale * factor));
  }

  onPointerDown(event: PointerEvent): void {
    this.dragging = true;
    this.dragMoved = false;
    this.lastPointerX = event.clientX;
    this.lastPointerY = event.clientY;
  }

  onPointerMove(event: PointerEvent): void {
    if (!this.dragging) return;
    const dx = event.clientX - this.lastPointerX;
    const dy = event.clientY - this.lastPointerY;
    if (Math.hypot(dx, dy) > 3) this.dragMoved = true;
    this.panX += dx;
    this.panY += dy;
    this.lastPointerX = event.clientX;
    this.lastPointerY = event.clientY;
  }

  onPointerUp(_event: PointerEvent): void {
    this.dragging = false;
  }

  onClick(event: MouseEvent): void {
    if (this.dragMoved) return;
    const canvas = this.canvasRef.nativeElement;
    const rect = canvas.getBoundingClientRect();
    const sx = event.clientX - rect.left;
    const sy = event.clientY - rect.top;

    let bestId: number | null = null;
    let bestDist = 18; // px hit radius

    for (const d of this.store.dronesMap.values()) {
      const [px, py] = this.worldToScreen(d.x, d.y, rect.width, rect.height);
      const dist = Math.hypot(px - sx, py - sy);
      if (dist <= bestDist) {
        bestDist = dist;
        bestId = d.droneId;
      }
    }
    this.store.selectDrone(bestId);
  }

  private syncSize(canvas: HTMLCanvasElement): void {
    const dpr = window.devicePixelRatio || 1;
    const w = canvas.clientWidth;
    const h = canvas.clientHeight;
    if (w > 0 && h > 0) {
      canvas.width = Math.floor(w * dpr);
      canvas.height = Math.floor(h * dpr);
    }
  }

  private worldToScreen(wx: number, wy: number, w: number, h: number): [number, number] {
    const cx = w / 2 + this.panX;
    const cy = h / 2 + this.panY;
    // x = East (+right), y = North (+up => -screenY)
    return [cx + (wx - HOME_X) * this.scale, cy - (wy - HOME_Y) * this.scale];
  }

  private draw(): void {
    const canvas = this.canvasRef.nativeElement;
    const ctx = canvas.getContext('2d');
    if (!ctx) return;

    const dpr = window.devicePixelRatio || 1;
    const w = canvas.width / dpr;
    const h = canvas.height / dpr;
    if (w <= 0 || h <= 0) return;

    ctx.save();
    ctx.scale(dpr, dpr);
    ctx.clearRect(0, 0, w, h);

    const [hx, hy] = this.worldToScreen(HOME_X, HOME_Y, w, h);

    // Range rings (every 100m = 1000 world units)
    ctx.strokeStyle = 'rgba(56, 189, 248, 0.14)';
    ctx.lineWidth = 1;
    ctx.font = '10px ui-monospace, monospace';
    ctx.fillStyle = 'rgba(148, 163, 184, 0.55)';
    for (const meters of [100, 200, 300, 400]) {
      const r = meters * 10 * this.scale;
      ctx.beginPath();
      ctx.arc(hx, hy, r, 0, Math.PI * 2);
      ctx.stroke();
      ctx.fillText(`${meters}m`, hx + 4, hy - r + 12);
    }

    // Crosshairs
    ctx.beginPath();
    ctx.moveTo(hx - 14, hy);
    ctx.lineTo(hx + 14, hy);
    ctx.moveTo(hx, hy - 14);
    ctx.lineTo(hx, hy + 14);
    ctx.strokeStyle = 'rgba(56, 189, 248, 0.35)';
    ctx.stroke();

    const now = performance.now();
    const selectedId = this.store.selectedDroneId();

    for (const d of this.store.dronesMap.values()) {
      const isStale = now - d.lastUpdatedPerfMs > STALE_THRESHOLD_MS;
      const [px, py] = this.worldToScreen(d.x, d.y, w, h);
      this.drawDrone(ctx, d, px, py, isStale, d.droneId === selectedId);
    }

    ctx.restore();
  }

  private drawDrone(
    ctx: CanvasRenderingContext2D,
    d: DroneState,
    px: number,
    py: number,
    isStale: boolean,
    isSelected: boolean
  ): void {
    let color = '#22d3ee'; // cyan (patrol)
    if (isStale) {
      color = '#64748b'; // slate (stale)
    } else if (d.flags & (TelemetryFlag.Fault | TelemetryFlag.LowBattery)) {
      color = '#f87171'; // red
    } else if (d.flags & TelemetryFlag.Returning) {
      color = '#fbbf24'; // amber
    } else if (d.flags & TelemetryFlag.Holding) {
      color = '#60a5fa'; // blue
    }

    if (isSelected) {
      ctx.beginPath();
      ctx.arc(px, py, 12, 0, Math.PI * 2);
      ctx.strokeStyle = '#ffffff';
      ctx.lineWidth = 1.5;
      ctx.stroke();
    }

    ctx.save();
    ctx.translate(px, py);
    // heading: 0 deg = North (-Y), clockwise
    ctx.rotate((d.heading * Math.PI) / 180);

    ctx.beginPath();
    ctx.moveTo(0, -7);
    ctx.lineTo(5, 5);
    ctx.lineTo(0, 2.5);
    ctx.lineTo(-5, 5);
    ctx.closePath();

    ctx.fillStyle = color;
    ctx.globalAlpha = isStale ? 0.45 : 0.95;
    ctx.fill();
    ctx.restore();

    ctx.fillStyle = isStale ? 'rgba(148,163,184,0.5)' : 'rgba(226,232,240,0.85)';
    ctx.font = '10px ui-monospace, monospace';
    ctx.fillText(`#${d.droneId}`, px + 8, py + 3);
  }
}
