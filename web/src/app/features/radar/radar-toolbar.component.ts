import { ChangeDetectionStrategy, Component, inject } from '@angular/core';
import { HlmBadgeImports } from '@spartan-ng/helm/badge';
import { FleetStoreService } from '../../core/services/fleet-store.service';
import { GroundWsService } from '../../core/services/ground-ws.service';

@Component({
  selector: 'app-radar-toolbar',
  standalone: true,
  imports: [HlmBadgeImports],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <header class="flex flex-wrap items-center justify-between gap-4 border-b border-border bg-card px-4 py-2.5">
      <div class="flex items-center gap-3">
        <span class="text-base font-semibold tracking-tight text-foreground">
          dground Radar
        </span>
        @switch (ws.connectionState()) {
          @case ('connected') {
            <span hlmBadge class="bg-emerald-500/20 text-emerald-300 border-emerald-500/40">
              WS Connected
            </span>
          }
          @case ('connecting') {
            <span hlmBadge class="bg-amber-500/20 text-amber-300 border-amber-500/40">
              Connecting...
            </span>
          }
          @default {
            <span hlmBadge variant="destructive">Disconnected</span>
          }
        }
      </div>

      <div class="flex flex-wrap items-center gap-4 text-xs text-muted-foreground">
        <div>
          Active:
          <span class="font-mono font-medium text-foreground">{{ store.activeCount() }}</span>
          @if (store.staleCount() > 0) {
            <span class="ml-1 font-mono text-amber-400">({{ store.staleCount() }} stale)</span>
          }
        </div>
        <div>
          Accepted:
          <span class="font-mono text-foreground">{{ store.groundStats().accepted }}</span>
        </div>
        <div>
          Rejected:
          <span class="font-mono text-foreground">{{ store.groundStats().rejected }}</span>
        </div>
        <div>
          Lost:
          <span class="font-mono text-foreground">{{ store.groundStats().lost }}</span>
        </div>
        <div>
          Late:
          <span class="font-mono text-foreground">{{ store.groundStats().late }}</span>
        </div>
      </div>
    </header>
  `,
})
export class RadarToolbarComponent {
  readonly ws = inject(GroundWsService);
  readonly store = inject(FleetStoreService);
}
