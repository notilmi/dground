import { ChangeDetectionStrategy, Component, inject } from '@angular/core';
import { HlmBadgeImports } from '@spartan-ng/helm/badge';
import { HlmTableImports } from '@spartan-ng/helm/table';
import { FleetStoreService } from '../../core/services/fleet-store.service';

@Component({
  selector: 'app-drone-list',
  standalone: true,
  imports: [HlmTableImports, HlmBadgeImports],
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <div hlmTableContainer class="max-h-[calc(100vh-12rem)] overflow-y-auto rounded-md border border-border">
      <table hlmTable class="text-xs">
        <thead hlmTHead>
          <tr hlmTr>
            <th hlmTh>ID</th>
            <th hlmTh>Alt</th>
            <th hlmTh>Bat</th>
            <th hlmTh>State</th>
          </tr>
        </thead>
        <tbody hlmTBody>
          @for (d of store.fleetList(); track d.droneId) {
            <tr
              hlmTr
              class="cursor-pointer transition-colors hover:bg-accent/60"
              [class.bg-accent]="store.selectedDroneId() === d.droneId"
              (click)="store.selectDrone(d.droneId)"
            >
              <td hlmTd class="font-mono font-medium">#{{ d.droneId }}</td>
              <td hlmTd class="font-mono">{{ d.altitude }}m</td>
              <td hlmTd class="font-mono">{{ d.battery }}%</td>
              <td hlmTd>
                @if (d.stale) {
                  <span hlmBadge variant="destructive">Stale</span>
                } @else {
                  <span hlmBadge variant="secondary">Live</span>
                }
              </td>
            </tr>
          }
        </tbody>
      </table>
    </div>
  `,
})
export class DroneListComponent {
  readonly store = inject(FleetStoreService);
}
