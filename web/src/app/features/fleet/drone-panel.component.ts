import { ChangeDetectionStrategy, Component, inject } from '@angular/core';
import { HlmBadgeImports } from '@spartan-ng/helm/badge';
import { HlmButtonImports } from '@spartan-ng/helm/button';
import { HlmCardImports } from '@spartan-ng/helm/card';
import { TelemetryFlag } from '../../core/protocol/telemetry-decoder';
import { DroneCommandName } from '../../core/protocol/ws-protocol';
import { CommandService } from '../../core/services/command.service';
import { FleetStoreService } from '../../core/services/fleet-store.service';

@Component({
  selector: 'app-drone-panel',
  standalone: true,
  imports: [HlmCardImports, HlmButtonImports, HlmBadgeImports],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    @if (store.selectedDrone(); as d) {
      <section hlmCard class="border-border bg-card">
        <div hlmCardHeader class="pb-3">
          <div class="flex items-center justify-between">
            <h3 hlmCardTitle class="text-base font-mono">Drone #{{ d.droneId }}</h3>
            @if (d.stale) {
              <span hlmBadge variant="destructive">STALE</span>
            } @else {
              <span hlmBadge class="bg-emerald-500/20 text-emerald-300 border-emerald-500/40">
                LIVE
              </span>
            }
          </div>
          <p hlmCardDescription class="text-xs font-mono">
            Seq {{ d.lastSequence }} · Updated {{ formatTime(d.lastUpdatedWallMs) }}
          </p>
        </div>

        <div hlmCardContent class="space-y-4 text-sm">
          <div class="grid grid-cols-2 gap-3 rounded-md border border-border bg-background/60 p-3">
            <div>
              <div class="text-xs text-muted-foreground">Altitude</div>
              <div class="font-mono font-medium">{{ d.altitude }} m</div>
            </div>
            <div>
              <div class="text-xs text-muted-foreground">Battery</div>
              <div class="font-mono font-medium">{{ d.battery }}%</div>
            </div>
            <div>
              <div class="text-xs text-muted-foreground">Heading</div>
              <div class="font-mono font-medium">{{ d.heading }}°</div>
            </div>
            <div>
              <div class="text-xs text-muted-foreground">Position (m)</div>
              <div class="font-mono font-medium">
                {{ (d.x / 10).toFixed(1) }}, {{ (d.y / 10).toFixed(1) }}
              </div>
            </div>
          </div>

          <div>
            <div class="mb-1.5 text-xs text-muted-foreground">Flags</div>
            <div class="flex flex-wrap gap-1.5">
              @if (d.flags === 0) {
                <span hlmBadge variant="secondary">Patrol</span>
              }
              @if (hasFlag(d.flags, Flag.Returning)) {
                <span hlmBadge class="bg-amber-500/20 text-amber-300 border-amber-500/40">
                  Returning
                </span>
              }
              @if (hasFlag(d.flags, Flag.Holding)) {
                <span hlmBadge class="bg-blue-500/20 text-blue-300 border-blue-500/40">
                  Holding
                </span>
              }
              @if (hasFlag(d.flags, Flag.LowBattery)) {
                <span hlmBadge variant="destructive">Low Battery</span>
              }
              @if (hasFlag(d.flags, Flag.Fault)) {
                <span hlmBadge variant="destructive">Fault</span>
              }
            </div>
          </div>

          <div class="space-y-2 pt-1">
            <div class="text-xs text-muted-foreground">Commands</div>
            <div class="grid grid-cols-3 gap-2">
              <button hlmBtn size="sm" variant="default" (click)="send(d.droneId, 'return_home')">
                Return Home
              </button>
              <button hlmBtn size="sm" variant="secondary" (click)="send(d.droneId, 'hold')">
                Hold
              </button>
              <button hlmBtn size="sm" variant="outline" (click)="send(d.droneId, 'resume')">
                Resume
              </button>
            </div>
          </div>

          @if (cmd.lastCommand(); as last) {
            <div class="flex items-center justify-between rounded-md border border-border bg-background/60 px-3 py-2 text-xs">
              <span class="font-mono text-muted-foreground">
                #{{ last.droneId }} {{ last.command }}
              </span>
              @switch (last.status) {
                @case ('accepted') {
                  <span hlmBadge class="bg-emerald-500/20 text-emerald-300 border-emerald-500/40">
                    accepted
                  </span>
                }
                @case ('pending') {
                  <span hlmBadge class="bg-amber-500/20 text-amber-300 border-amber-500/40">
                    pending...
                  </span>
                }
                @default {
                  <span hlmBadge variant="destructive">{{ last.status }}</span>
                }
              }
            </div>
          }
        </div>
      </section>
    } @else {
      <section hlmCard class="border-border bg-card">
        <div hlmCardContent class="py-10 text-center text-sm text-muted-foreground">
          Click a drone on the radar or in the Fleet list to inspect telemetry and send commands.
        </div>
      </section>
    }
  `,
})
export class DronePanelComponent {
  readonly store = inject(FleetStoreService);
  readonly cmd = inject(CommandService);
  readonly Flag = TelemetryFlag;

  hasFlag(flags: number, bit: number): boolean {
    return (flags & bit) !== 0;
  }

  send(droneId: number, command: DroneCommandName): void {
    this.cmd.sendCommand(droneId, command);
  }

  formatTime(wallMs: number): string {
    return new Date(wallMs).toLocaleTimeString();
  }
}
